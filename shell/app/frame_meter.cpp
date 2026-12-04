#include "frame_meter.h"

#include "shell_touch.h"

#include <QFile>
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <QOpenGLFunctions>
#include <QQuickWindow>
#include <QSaveFile>
#include <QScreen>
#include <QWaylandCompositor>
#include <QWaylandSurface>

#include <algorithm>
#include <ctime>

namespace {

const char kRequest[] = "/tmp/naomi-frames.req";
const char kDump[] = "/tmp/naomi-frames.txt";
const char kClientDump[] = "/tmp/naomi-commits.txt";

qint64 nowNs()
{
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return qint64(ts.tv_sec) * 1000000000 + ts.tv_nsec;
}

} // namespace

FrameMeter::FrameMeter(QObject *parent)
    : QObject(parent)
    , m_ns(kRing, 0)
{
}

void FrameMeter::attach(QQuickWindow *window)
{
    m_window = window;
    const double hz = window->screen() ? window->screen()->refreshRate() : 60.0;
    m_periodNs = 1e9 / (hz > 1 ? hz : 60.0);
    connect(window, &QQuickWindow::frameSwapped, this, [this] { swapped(); }, Qt::DirectConnection);
    if (qEnvironmentVariableIntValue("NAOMI_FRAMESTATS") > 0) {
        m_stage.assign(size_t(kRing) * 6, 0);
        m_pos.assign(kRing, -1);
        connect(window, &QQuickWindow::beforeSynchronizing, this, [this] { m_now[0] = nowNs(); }, Qt::DirectConnection);
        connect(window, &QQuickWindow::afterSynchronizing, this, [this] { m_now[1] = nowNs(); }, Qt::DirectConnection);
        connect(window, &QQuickWindow::beforeRendering, this, [this] { m_now[2] = nowNs(); }, Qt::DirectConnection);
        connect(window, &QQuickWindow::afterRendering, this, [this] {
            m_now[3] = nowNs();
            if (m_finish.load(std::memory_order_relaxed))
                if (QOpenGLContext *gl = QOpenGLContext::currentContext())
                    gl->functions()->glFinish();
            m_now[4] = nowNs();
            m_nowPos = m_probe.load(std::memory_order_relaxed) ? readRuler() : -1;
            if (m_probeCol.load(std::memory_order_relaxed))
                readColumns();
        }, Qt::DirectConnection);
        connect(&m_poll, &QTimer::timeout, this, [this] {
            if (QFile::exists(kRequest))
                dump();
            m_finish = QFile::exists(QStringLiteral("/tmp/naomi-glfinish"));
            m_probe = QFile::exists(QStringLiteral("/tmp/naomi-probe"));
            m_probeCol = QFile::exists(QStringLiteral("/tmp/naomi-probe-col"));
            if (const bool spin = QFile::exists(QStringLiteral("/tmp/naomi-spin")); spin != m_spin) {
                m_spin = spin;
                emit spinChanged();
            }
        });
        m_poll.start(200);
    }
}

void FrameMeter::watch(QWaylandCompositor *compositor)
{
    if (!compositor || qEnvironmentVariableIntValue("NAOMI_FRAMESTATS") <= 0)
        return;
    m_client.assign(kRing, 0);
    connect(compositor, &QWaylandCompositor::surfaceCreated, this, [this](QWaylandSurface *surface) {
        connect(surface, &QWaylandSurface::redraw, this, [this] {
            const qint64 t = nowNs();
            std::lock_guard<std::mutex> lock(m_mutex);
            m_client[m_clientCount++ % kRing] = t;
        });
    });
}

// Линейка тестовой страницы (device/webtest/scroll.html) в строке экрана y = 1300: 19 полос по 55 пикселей от левого
// края. Крайние — красная и синяя (по ним видно, что линейка на экране), между ними 17 разрядов кода Грея, младший
// слева; единица — белая. Поток отрисовки, после команд сцены.
qint32 FrameMeter::readRuler()
{
    QOpenGLContext *gl = QOpenGLContext::currentContext();
    if (!gl || !m_window)
        return -1;
    constexpr int kStrip = 55, kBits = 17, kRow = 1300;
    const int height = int(m_window->height() * m_window->effectiveDevicePixelRatio() + 0.5);
    uchar row[(kBits + 2) * kStrip * 4];
    m_window->beginExternalCommands();
    gl->functions()->glReadPixels(0, height - 1 - kRow, (kBits + 2) * kStrip, 1, GL_RGBA, GL_UNSIGNED_BYTE, row);
    m_window->endExternalCommands();
    const auto at = [&row](int strip) { return row + (strip * kStrip + kStrip / 2) * 4; };
    const uchar *red = at(0), *blue = at(kBits + 1);
    if (red[0] < 200 || red[1] > 60 || red[2] > 60 || blue[2] < 200 || blue[0] > 60 || blue[1] > 60)
        return -1;
    quint32 gray = 0;
    for (int bit = 0; bit < kBits; ++bit) {
        const uchar *p = at(bit + 1);
        if (p[0] + p[1] + p[2] > 380)
            gray |= 1u << bit;
    }
    quint32 value = gray;
    for (quint32 shift = gray >> 1; shift; shift >>= 1)
        value ^= shift;
    return qint32(value);
}

// «Глаз» для любой страницы: четыре столбца кадра (строки 500…1899 от верха — без шапки сайта и строки адреса),
// яркость байтом. Поток отрисовки, после команд сцены.
namespace {
constexpr int kColX[4] = {150, 400, 700, 950};
constexpr int kColTop = 500, kColRows = 1400, kColBytes = 4 * kColRows, kColFrames = 2048, kMaxShift = 320;
}

void FrameMeter::readColumns()
{
    QOpenGLContext *gl = QOpenGLContext::currentContext();
    if (!gl || !m_window)
        return;
    if (m_cols.empty()) {
        m_cols.resize(size_t(kColFrames) * kColBytes);
        m_colTime.assign(kColFrames, 0);
    }
    const int height = int(m_window->height() * m_window->effectiveDevicePixelRatio() + 0.5);
    if (height < kColTop + kColRows)
        return;
    // Чтение отложенное: столбцы этого кадра видеочип сам кладёт в буфер (PBO), а забираем их кадром позже,
    // когда они точно готовы. Прямое чтение заставляло оболочку каждый кадр ждать видеочип — на тяжёлой странице
    // замер сам давал пропуски.
    QOpenGLExtraFunctions *f = gl->extraFunctions();
    constexpr int kBytes = 4 * kColRows * 4;
    static GLuint pbo[2] = {0, 0};
    static qint64 pboTime[2] = {0, 0};
    static quint64 turn = 0;
    m_window->beginExternalCommands();
    if (!pbo[0]) {
        f->glGenBuffers(2, pbo);
        for (GLuint id : pbo) {
            f->glBindBuffer(GL_PIXEL_PACK_BUFFER, id);
            f->glBufferData(GL_PIXEL_PACK_BUFFER, kBytes, nullptr, GL_STREAM_READ);
        }
    }
    const int now = int(turn % 2), before = 1 - now;
    if (pboTime[before]) {   // прошлый кадр
        f->glBindBuffer(GL_PIXEL_PACK_BUFFER, pbo[before]);
        if (const auto *rgba = static_cast<const uchar *>(f->glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, kBytes, GL_MAP_READ_BIT))) {
            const size_t slot = size_t(m_colCount % kColFrames);
            uchar *out = &m_cols[slot * kColBytes];
            for (int c = 0; c < 4; ++c)
                for (int y = 0; y < kColRows; ++y) {   // строки приходят снизу вверх: первая — нижняя
                    const uchar *p = rgba + (c * kColRows + kColRows - 1 - y) * 4;
                    out[c * kColRows + y] = uchar((p[0] * 77 + p[1] * 150 + p[2] * 29) >> 8);
                }
            f->glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
            m_colTime[slot] = pboTime[before];
            ++m_colCount;
        }
    }
    f->glBindBuffer(GL_PIXEL_PACK_BUFFER, pbo[now]);
    for (int c = 0; c < 4; ++c)
        f->glReadPixels(kColX[c], height - kColTop - kColRows, 1, kColRows, GL_RGBA, GL_UNSIGNED_BYTE,
                        reinterpret_cast<void *>(quintptr(c * kColRows * 4)));
    f->glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    m_window->endExternalCommands();
    pboTime[now] = m_now[3];
    ++turn;
}

// Сдвиг картинки между соседними кадрами: при каком сдвиге столбцы сходятся лучше всего (сумма модулей разностей).
// Положительный — картинка ушла вверх (страницу листают вниз). Уверенность: во сколько раз лучший сдвиг лучше
// среднего (1 — различить нельзя: пустое место); 0 — кадры одинаковые.
void FrameMeter::dumpShifts()
{
    if (m_cols.empty() || m_probeCol.load())   // пока идёт запись, кольцо трогает поток отрисовки
        return;
    QByteArray text;
    const quint64 have = std::min<quint64>(m_colCount, kColFrames);
    for (quint64 i = have - 1; i > 0 && have > 1; --i) {
        const size_t a = size_t((m_colCount - i - 1) % kColFrames), b = size_t((m_colCount - i) % kColFrames);
        const uchar *pa = &m_cols[a * kColBytes], *pb = &m_cols[b * kColBytes];
        if (m_colTime[b] - m_colTime[a] > 200000000 || std::equal(pa, pa + kColBytes, pb)) {
            text += QByteArray::number(m_colTime[b]) + " 0 0\n";
            continue;
        }
        double best = 1e18, sum = 0;
        int bestShift = 0;
        for (int s = -kMaxShift; s <= kMaxShift; ++s) {
            // строка y прошлого кадра оказалась на строке y − s нового
            const int from = std::max(0, s), to = std::min(kColRows, kColRows + s);
            quint64 sad = 0;
            for (int c = 0; c < 4; ++c) {
                const uchar *x = pa + c * kColRows, *y = pb + c * kColRows - s;
                for (int r = from; r < to; ++r)
                    sad += quint64(std::abs(int(x[r]) - int(y[r])));
            }
            const double mean = double(sad) / (to - from);
            sum += mean;
            if (mean < best) {
                best = mean;
                bestShift = s;
            }
        }
        const double average = sum / (2 * kMaxShift + 1);
        text += QByteArray::number(m_colTime[b]) + ' ' + QByteArray::number(bestShift) + ' '
                + QByteArray::number(average / (best + 0.05), 'f', 1) + '\n';
    }
    QSaveFile out(QStringLiteral("/tmp/naomi-shift.txt"));
    if (out.open(QIODevice::WriteOnly)) {
        out.write(text);
        out.commit();
    }
}

// пропуск — пауза от 1,5 до 6 периодов (длиннее — покой, не пропуск): как считал eglfs_naomi
void FrameMeter::swapped()
{
    const qint64 t = nowNs();
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_last) {
        const double gap = double(t - m_last);
        if (gap > 1.5 * m_periodNs && gap < 6 * m_periodNs)
            ++m_drops;
        if (gap > 0.97 * m_periodNs && gap < 1.03 * m_periodNs) {
            m_gapSum += gap;
            ++m_gapCount;
        }
    }
    m_last = t;
    m_ns[m_count++ % kRing] = t;
    if (!m_stage.empty()) {
        m_pos[m_stageCount % kRing] = m_nowPos;
        qint64 *at = &m_stage[size_t(m_stageCount++ % kRing) * 6];
        std::copy(m_now, m_now + 5, at);
        at[5] = t;
    }
}

double FrameMeter::measuredHz()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_gapCount >= 1000 ? 1e9 * double(m_gapCount) / m_gapSum : 0;
}

void FrameMeter::snapshot(NaomiFrameSnapshot *out)
{
    std::vector<double> gaps;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        out->refreshHz = m_periodNs > 0 ? 1e9 / m_periodNs : 0;
        out->frames = m_count;
        out->drops = m_drops;
        const qint64 from = nowNs() - 1000000000;
        const quint64 have = std::min<quint64>(m_count, kRing);
        qint64 next = 0;
        for (quint64 i = 0; i < have; ++i) {   // от нового к старому
            const qint64 t = m_ns[(m_count - 1 - i) % kRing];
            if (t < from)
                break;
            if (next && double(next - t) < 6 * m_periodNs)
                gaps.push_back((next - t) / 1e6);
            next = t;
        }
        out->fps = have ? double(gaps.size() + (next ? 1 : 0)) : 0;
    }
    if (gaps.empty()) {
        out->fps = 0;
        out->medianMs = out->p95Ms = out->maxMs = 0;
        return;
    }
    std::sort(gaps.begin(), gaps.end());
    out->medianMs = gaps[gaps.size() / 2];
    out->p95Ms = gaps[std::min(gaps.size() - 1, size_t(gaps.size() * 0.95))];
    out->maxMs = gaps.back();
}

void FrameMeter::dump()
{
    ShellTouch::dump();
    QByteArray text;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        const quint64 have = std::min<quint64>(m_count, kRing);
        text.reserve(int(have) * 16 + 64);
        text += "period " + QByteArray::number(qint64(m_periodNs)) + '\n';
        for (quint64 i = have; i > 0; --i)
            text += QByteArray::number(m_ns[(m_count - i) % kRing]) + '\n';
    }
    if (!m_client.empty()) {
        QByteArray clients;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            const quint64 have = std::min<quint64>(m_clientCount, kRing);
            clients.reserve(int(have) * 16);
            for (quint64 i = have; i > 0; --i)
                clients += QByteArray::number(m_client[(m_clientCount - i) % kRing]) + '\n';
        }
        QSaveFile out(QString::fromLatin1(kClientDump));
        if (out.open(QIODevice::WriteOnly)) {
            out.write(clients);
            out.commit();
        }
    }
    if (!m_stage.empty()) {
        QByteArray stages;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            const quint64 have = std::min<quint64>(m_stageCount, kRing);
            for (quint64 i = have; i > 0; --i) {
                const qint64 *at = &m_stage[size_t((m_stageCount - i) % kRing) * 6];
                for (int k = 0; k < 6; ++k)
                    stages += QByteArray::number(at[k]) + (k < 5 ? ' ' : '\n');
            }
        }
        QByteArray probe;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            const quint64 have = std::min<quint64>(m_stageCount, kRing);
            for (quint64 i = have; i > 0; --i) {
                const size_t k = size_t((m_stageCount - i) % kRing);
                probe += QByteArray::number(m_stage[k * 6 + 5]) + ' ' + QByteArray::number(m_pos[k]) + '\n';
            }
        }
        dumpShifts();
        QSaveFile probeOut(QStringLiteral("/tmp/naomi-probe.txt"));
        if (probeOut.open(QIODevice::WriteOnly)) {
            probeOut.write(probe);
            probeOut.commit();
        }
        QSaveFile out(QStringLiteral("/tmp/naomi-stages.txt"));
        if (out.open(QIODevice::WriteOnly)) {
            out.write(stages);
            out.commit();
        }
    }
    QSaveFile file(QString::fromLatin1(kDump));
    if (file.open(QIODevice::WriteOnly)) {
        file.write(text);
        file.commit();
    }
    QFile::remove(kRequest);
}
