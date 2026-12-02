#include "frame_meter.h"

#include <QFile>
#include <QQuickWindow>
#include <QSaveFile>
#include <QScreen>

#include <algorithm>
#include <ctime>

namespace {

const char kRequest[] = "/tmp/naomi-frames.req";
const char kDump[] = "/tmp/naomi-frames.txt";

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
        connect(&m_poll, &QTimer::timeout, this, [this] {
            if (QFile::exists(kRequest))
                dump();
            if (const bool spin = QFile::exists(QStringLiteral("/tmp/naomi-spin")); spin != m_spin) {
                m_spin = spin;
                emit spinChanged();
            }
        });
        m_poll.start(200);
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
    }
    m_last = t;
    m_ns[m_count++ % kRing] = t;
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
    QByteArray text;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        const quint64 have = std::min<quint64>(m_count, kRing);
        text.reserve(int(have) * 16 + 64);
        text += "period " + QByteArray::number(qint64(m_periodNs)) + '\n';
        for (quint64 i = have; i > 0; --i)
            text += QByteArray::number(m_ns[(m_count - i) % kRing]) + '\n';
    }
    QSaveFile file(QString::fromLatin1(kDump));
    if (file.open(QIODevice::WriteOnly)) {
        file.write(text);
        file.commit();
    }
    QFile::remove(kRequest);
}
