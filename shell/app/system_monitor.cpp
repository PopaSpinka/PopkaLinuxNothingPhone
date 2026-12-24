#include "system_monitor.h"

#include "desktop_screen.h"

#include <QDir>
#include <QFile>
#include <QLoggingCategory>
#include <QSGGeometryNode>
#include <QSGVertexColorMaterial>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

Q_LOGGING_CATEGORY(lcMonitor, "naomi.monitor")

namespace {

QByteArray slurp(const QString &path)
{
    if (path.isEmpty())   // датчика нет — без строки QFile в журнале на каждый замер
        return QByteArray();
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// значение строки «ключ число» (meminfo, vmstat, cpu.stat, memory.stat); нет — 0
quint64 field(const QByteArray &text, const char *key)
{
    const QByteArray k = QByteArray(key) + ' ';
    int at = text.startsWith(k) ? 0 : text.indexOf('\n' + k);
    if (at < 0)
        return 0;
    at += (at ? 1 : 0) + k.size();
    while (at < text.size() && (text[at] == ' ' || text[at] == ':'))
        ++at;
    quint64 v = 0;
    for (; at < text.size() && text[at] >= '0' && text[at] <= '9'; ++at)
        v = v * 10 + quint64(text[at] - '0');
    return v;
}

// строка /proc/stat одного ядра (или всех): занято и всего, тики
bool cpuLine(const QByteArray &stat, const QByteArray &name, quint64 &busy, quint64 &all)
{
    const int at = stat.startsWith(name + ' ') ? 0 : stat.indexOf('\n' + name + ' ');
    if (at < 0)
        return false;
    const QList<QByteArray> f = stat.mid(at, stat.indexOf('\n', at + 1) - at).simplified().split(' ');
    if (f.size() < 8)
        return false;
    all = 0;
    for (int i = 1; i < 9 && i < f.size(); ++i)
        all += f[i].toULongLong();
    busy = all - f[4].toULongLong() - f[5].toULongLong();   // без простоя и ожидания диска
    return true;
}

const char kCgroup[] = "/sys/fs/cgroup/lxc.payload.waydroid";
const QColor kBad(0xd9, 0x70, 0x5f), kAmber(0xd8, 0xb2, 0x5a);

} // namespace

SystemMonitor::SystemMonitor(QObject *parent)
    : QObject(parent)
{
    m_pool.setMaxThreadCount(1);
    m_timer.setInterval(1000);
    m_timer.setTimerType(Qt::PreciseTimer);   // ровно секунда: «кадров в секунду» — без поправок
    connect(&m_timer, &QTimer::timeout, this, [this] { sample(false); });
}

void SystemMonitor::setActive(bool on)
{
    if (on == m_timer.isActive())
        return;
    if (m_desk)
        m_desk->setPulse(on);
    if (on) {
        m_pool.waitForDone();   // прошлый замер дочитан: дальше счётчики снова правит только поток замера
        ++m_epoch;
        if (m_skinPath.isEmpty()) {   // зоны тепла — по именам, один раз
            const QDir zones(QStringLiteral("/sys/class/thermal"));
            for (const QString &z : zones.entryList({QStringLiteral("thermal_zone*")}, QDir::Dirs)) {
                const QByteArray type = slurp(zones.filePath(z + "/type")).trimmed();
                // Pixel 5 (ядро Android): skin-therm и cpu-1-0-usr; Nothing Phone (1) (основное ядро): sdm-skin-thermal
                // и cpuss0-thermal
                if (type == "skin-therm" || type == "sdm-skin-thermal")
                    m_skinPath = zones.filePath(z + "/temp");
                else if (type == "cpu-1-0-usr" || type == "cpuss0-thermal")
                    m_chipPath = zones.filePath(z + "/temp");
            }
        }
        m_count = m_head = 0;   // прошлая минута — давно: график с чистого листа
        sample(true);
        m_timer.start();
    } else {
        m_timer.stop();
    }
    emit activeChanged();
}

void SystemMonitor::push(const std::array<float, LaneCount> &v)
{
    for (int lane = 0; lane < LaneCount; ++lane)
        m_hist[lane][m_head] = v[lane];
    m_head = (m_head + 1) % kSeconds;
    m_count = std::min(m_count + 1, kSeconds);
}

// first — открыли только что: запомнить счётчики, цифры — со следующего замера
void SystemMonitor::sample(bool first)
{
    const double dt = first || !m_since.isValid() ? 1.0 : std::max(0.2, m_since.nsecsElapsed() / 1e9);
    m_since.start();
    QVariantMap now;
    std::array<float, LaneCount> lane{};

    // кадры стола
    DesktopScreen::Pulse pulse;
    if (m_desk) {
        pulse = m_desk->takePulse();
        now["hz"] = m_desk->rateHz();
        now["width"] = m_desk->pixelSize().width();
        now["height"] = m_desk->pixelSize().height();
    }
    now["fps"] = qRound(pulse.frames / dt);
    now["frameMs"] = pulse.medianMs;
    now["worstMs"] = pulse.worstMs;
    lane[Frames] = float(pulse.worstMs);
    lane[Missed] = float(pulse.missed);
    if (m_reading.exchange(true))   // прошлый замер ещё читает файлы (ядро задержало датчик) — эту секунду пропускаем
        return;
    m_pool.start([this, first, dt, now, lane] { read(first, dt, now, lane); });
}

// Поток замера: файлы /proc и /sys; готовое — потоку интерфейса
void SystemMonitor::read(bool first, double dt, QVariantMap now, std::array<float, LaneCount> lane)
{

    // процессор: все ядра и главное (последнее)
    const QByteArray stat = slurp(QStringLiteral("/proc/stat"));
    quint64 busy = 0, all = 0;
    double cpu = 0, prime = 0;
    if (cpuLine(stat, "cpu", busy, all)) {
        if (all > m_cpuAll)
            cpu = 100.0 * double(busy - m_cpuBusy) / double(all - m_cpuAll);
        m_cpuBusy = busy;
        m_cpuAll = all;
    }
    for (int n = 15; n >= 0; --n)
        if (cpuLine(stat, "cpu" + QByteArray::number(n), busy, all)) {
            if (all > m_primeAll)
                prime = 100.0 * double(busy - m_primeBusy) / double(all - m_primeAll);
            m_primeBusy = busy;
            m_primeAll = all;
            break;
        }
    now["cpu"] = cpu;
    now["prime"] = prime;
    lane[Cpu] = float(cpu);

    // видеочип
    const QList<QByteArray> gb = slurp(QStringLiteral("/sys/class/kgsl/kgsl-3d0/gpubusy")).simplified().split(' ');
    const double gpu = gb.size() == 2 && gb[1].toDouble() > 0 ? 100.0 * gb[0].toDouble() / gb[1].toDouble() : 0;
    now["gpu"] = gpu;
    // частота: kgsl у ядра Android; у основного ядра (Nothing) — devfreq видеочипа, а доли занятости там нет (0 %)
    QByteArray gpuHz = slurp(QStringLiteral("/sys/class/kgsl/kgsl-3d0/gpuclk"));
    if (gpuHz.isEmpty())
        gpuHz = slurp(QStringLiteral("/sys/class/devfreq/3d00000.gpu/cur_freq"));
    now["gpuMhz"] = qRound(gpuHz.trimmed().toDouble() / 1e6);
    lane[Gpu] = float(gpu);

    // память и диск
    const QByteArray mem = slurp(QStringLiteral("/proc/meminfo"));
    const double total = field(mem, "MemTotal:") / 1048576.0;
    now["memTotalGb"] = total;
    now["memGb"] = total - field(mem, "MemAvailable:") / 1048576.0;
    const QByteArray vm = slurp(QStringLiteral("/proc/vmstat"));
    const quint64 pages = field(vm, "pgpgin") + field(vm, "pgpgout");   // КБ
    const double disk = pages > m_pages ? double(pages - m_pages) / 1024.0 / dt : 0;
    m_pages = pages;
    now["diskMb"] = disk;
    lane[Disk] = float(disk);

    // тепло
    const double skin = slurp(m_skinPath).trimmed().toDouble() / 1000.0;
    now["skin"] = skin;
    now["chip"] = slurp(m_chipPath).trimmed().toDouble() / 1000.0;
    bool hot = false;
    for (const char *policy : {"policy6", "policy7"}) {
        const QString base = QStringLiteral("/sys/devices/system/cpu/cpufreq/%1/").arg(QLatin1String(policy));
        const qint64 cap = slurp(base + "scaling_max_freq").trimmed().toLongLong();
        hot = hot || (cap > 0 && cap < slurp(base + "cpuinfo_max_freq").trimmed().toLongLong());
    }
    now["hot"] = hot;
    lane[Temp] = float(skin);

    // Android: группа процессов Waydroid
    const quint64 used = field(slurp(QString::fromLatin1(kCgroup) + "/cpu.stat"), "usage_usec");
    const double android = used > m_androidUs ? double(used - m_androidUs) / 1e4 / dt : 0;
    m_androidUs = used;
    const QByteArray ms = slurp(QString::fromLatin1(kCgroup) + "/memory.stat");
    now["android"] = android;
    now["androidGb"] = double(field(ms, "anon") + field(ms, "shmem")) / 1073741824.0;
    lane[Android] = float(android);

    m_reading = false;
    if (first)
        return;
    QMetaObject::invokeMethod(this, [this, now, lane, epoch = m_epoch]() mutable {
        if (epoch != m_epoch || !m_timer.isActive())   // окно закрыли или открыли заново, пока читали
            return;
        push(lane);
        int missed = 0;
        for (int i = 0; i < m_count; ++i)
            missed += int(at(Missed, i));
        now["missed"] = missed;
        m_now = now;
        // для сверки с прогоном стола: QT_LOGGING_RULES=naomi.monitor.debug=true
        qCDebug(lcMonitor, "кадров %d, кадр %.1f мс (худший %.1f), пропусков %d; процессор %.0f %%, видеочип %.0f %%, "
                "диск %.0f МБ/с, Android %.0f %%", now["fps"].toInt(), now["frameMs"].toDouble(), now["worstMs"].toDouble(),
                int(lane[Missed]), now["cpu"].toDouble(), now["gpu"].toDouble(), now["diskMb"].toDouble(),
                now["android"].toDouble());
        emit sampled();
    }, Qt::QueuedConnection);
}

MonitorGraph::MonitorGraph(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);
    connect(this, &MonitorGraph::changed, this, [this] { update(); });
}

void MonitorGraph::setMonitor(SystemMonitor *monitor)
{
    if (monitor == m_monitor)
        return;
    if (m_monitor)
        disconnect(m_monitor, nullptr, this, nullptr);
    m_monitor = monitor;
    if (m_monitor)
        connect(m_monitor, &SystemMonitor::sampled, this, [this] { update(); });
    emit changed();
}

namespace {

using Vertex = QSGGeometry::ColoredPoint2D;

// цвет вершины: материал ждёт цвет, уже умноженный на прозрачность
struct Ink
{
    uchar r, g, b, a;
    Ink(const QColor &c, double alpha)
        : r(uchar(std::lround(c.red() * alpha))), g(uchar(std::lround(c.green() * alpha)))
        , b(uchar(std::lround(c.blue() * alpha))), a(uchar(std::lround(255 * alpha))) {}
};

struct Mesh
{
    std::vector<Vertex> v;
    void point(QPointF p, Ink c)
    {
        Vertex x;
        x.set(float(p.x()), float(p.y()), c.r, c.g, c.b, c.a);
        v.push_back(x);
    }
    void tri(QPointF a, Ink ca, QPointF b, Ink cb, QPointF c, Ink cc) { point(a, ca); point(b, cb); point(c, cc); }
    // четырёхугольник a–b сверху, c–d снизу (a над c, b над d)
    void quad(QPointF a, Ink ca, QPointF b, Ink cb, QPointF c, Ink cc, QPointF d, Ink cd)
    {
        tri(a, ca, b, cb, c, cc);
        tri(c, cc, b, cb, d, cd);
    }
    void rect(double x0, double y0, double x1, double y1, Ink c)
    {
        quad({x0, y0}, c, {x1, y0}, c, {x0, y1}, c, {x1, y1}, c);
    }
};

constexpr double kFeather = 0.6;   // кайма сглаживания, точки стола (≈ пиксель монитора при масштабе 1,6)

} // namespace

// Сцена: порог (пунктир), секунды с пропусками, заливка под линией, линия, точка «сейчас» — одним набором
// треугольников с цветом в вершинах; порядок вершин — порядок наложения
QSGNode *MonitorGraph::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    const double w = width(), h = height();
    if (!m_monitor || w <= 0 || h <= 0 || m_max <= m_min) {
        delete old;
        return nullptr;
    }
    const int n = m_monitor->count();
    const double step = w / (SystemMonitor::kSeconds - 1);
    auto xOf = [&](int i) { return w - (n - 1 - i) * step; };
    auto yOf = [&](double v) { return h - 1 - std::clamp((v - m_min) / (m_max - m_min), 0.0, 1.0) * (h - 2); };

    Mesh mesh;
    mesh.v.reserve(size_t(n) * 24 + 256);
    if (m_limit > m_min && m_limit < m_max) {   // порог: штрих 2, пропуск 3
        const Ink c(kAmber, 0.45);
        const double y = std::round(yOf(m_limit));
        for (double x = 0; x < w; x += 5)
            mesh.rect(x, y, std::min(x + 2, w), y + 1, c);
    }
    if (m_marks) {
        const Ink c(kBad, m_marks > 1 ? 0.9 : 0.45);
        for (int i = 0; i < n; ++i)
            if (m_monitor->at(SystemMonitor::Missed, i) > 0) {
                const double x = std::round(xOf(i));
                mesh.rect(x - 1, 0, x, h, c);
            }
    }
    if (n >= 1) {
        std::vector<QPointF> line(static_cast<size_t>(n));
        for (int i = 0; i < n; ++i)
            line[size_t(i)] = QPointF(xOf(i), yOf(m_monitor->at(m_lane, i)));
        const Ink solid(m_color, 1), clear(m_color, 0);
        if (n > 1) {
            const Ink fill(m_color, 0.13);
            for (size_t i = 0; i + 1 < line.size(); ++i)
                mesh.quad(line[i], fill, line[i + 1], fill, {line[i].x(), h}, fill, {line[i + 1].x(), h}, fill);
            // линия 1,4 точки: в каждой точке — поперечник по биссектрисе соседних отрезков (острый излом — не длиннее
            // двух толщин), по нему четыре вершины: кайма, край, край, кайма
            const double core = 0.7 - kFeather / 2, outer = 0.7 + kFeather / 2;
            std::vector<QPointF> across(line.size());
            auto normal = [](QPointF a, QPointF b) {
                const QPointF d = b - a;
                const double len = std::hypot(d.x(), d.y());
                return len > 0 ? QPointF(-d.y() / len, d.x() / len) : QPointF(0, 1);
            };
            for (size_t i = 0; i < line.size(); ++i) {
                const QPointF a = normal(line[i > 0 ? i - 1 : i], line[i > 0 ? i : i + 1]);
                const QPointF b = normal(line[i + 1 < line.size() ? i : i - 1], line[i + 1 < line.size() ? i + 1 : i]);
                QPointF m = a + b;
                const double len = std::hypot(m.x(), m.y());
                m = len > 1e-6 ? m / len : a;
                const double cosHalf = m.x() * a.x() + m.y() * a.y();
                across[i] = m * std::min(2.0, 1.0 / std::max(cosHalf, 1e-3));
            }
            for (size_t i = 0; i + 1 < line.size(); ++i) {
                const QPointF p = line[i], q = line[i + 1], u = across[i], t = across[i + 1];
                mesh.quad(p - u * outer, clear, q - t * outer, clear, p - u * core, solid, q - t * core, solid);
                mesh.quad(p - u * core, solid, q - t * core, solid, p + u * core, solid, q + t * core, solid);
                mesh.quad(p + u * core, solid, q + t * core, solid, p + u * outer, clear, q + t * outer, clear);
            }
        }
        // точка «сейчас»: круг радиуса 2 со сглаженным краем
        const QPointF c(std::min(line.back().x(), w - 2), std::clamp(line.back().y(), 2.0, h - 2));
        constexpr int kSides = 16;
        const double r0 = 2 - kFeather / 2, r1 = 2 + kFeather / 2;
        for (int k = 0; k < kSides; ++k) {
            const double a0 = 2 * M_PI * k / kSides, a1 = 2 * M_PI * (k + 1) / kSides;
            const QPointF d0(std::cos(a0), std::sin(a0)), d1(std::cos(a1), std::sin(a1));
            mesh.tri(c, solid, c + d0 * r0, solid, c + d1 * r0, solid);
            mesh.quad(c + d0 * r0, solid, c + d1 * r0, solid, c + d0 * r1, clear, c + d1 * r1, clear);
        }
    }
    if (mesh.v.empty()) {
        delete old;
        return nullptr;
    }

    auto *node = static_cast<QSGGeometryNode *>(old);
    if (!node) {
        node = new QSGGeometryNode;
        auto *geometry = new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), 0);
        geometry->setDrawingMode(QSGGeometry::DrawTriangles);
        node->setGeometry(geometry);
        node->setMaterial(new QSGVertexColorMaterial);
        node->setFlags(QSGNode::OwnsGeometry | QSGNode::OwnsMaterial);
    }
    QSGGeometry *geometry = node->geometry();
    geometry->allocate(int(mesh.v.size()));
    std::memcpy(geometry->vertexData(), mesh.v.data(), mesh.v.size() * sizeof(Vertex));
    node->markDirty(QSGNode::DirtyGeometry);
    return node;
}
