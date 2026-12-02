#include "gpu.h"

#include <QFile>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcGpu, "naomid.gpu")

namespace {

// Nothing Phone 1: Adreno 642L, открытый драйвер msm — частотой ведает devfreq (у Pixel 5 был kgsl с уровнями).
// Ступени (available_frequencies): 315, 450, 550, 608 МГц; в покое регулятор simple_ondemand стоит на 315.
const char kDir[] = "/sys/class/devfreq/3d00000.gpu/";
const qint64 kFastHz = 450000000;   // «не ниже» по просьбе: замер плавности 2 декабря 2026 (docs/SMOOTH.md)

qint64 readNum(const char *name)
{
    QFile f(QString::fromLatin1(kDir) + QLatin1String(name));
    if (!f.open(QIODevice::ReadOnly))
        return -1;
    bool ok = false;
    const qint64 v = f.readAll().trimmed().toLongLong(&ok);
    return ok ? v : -1;
}

// самая низкая и самая высокая ступени
QPair<qint64, qint64> range()
{
    QFile f(QString::fromLatin1(kDir) + QLatin1String("available_frequencies"));
    qint64 lo = -1, hi = -1;
    if (f.open(QIODevice::ReadOnly))
        for (const QByteArray &v : f.readAll().simplified().split(' ')) {
            const qint64 hz = v.toLongLong();
            if (hz > 0) {
                lo = lo < 0 ? hz : qMin(lo, hz);
                hi = qMax(hi, hz);
            }
        }
    return {lo, hi};
}

} // namespace

Gpu::Gpu(QObject *parent)
    : BusObject("/org/naomi/Phone/Gpu", "org.naomi.Phone.Gpu", parent)
{
    set("Fast", false);
    // «свой» уровень — не то, что стоит сейчас (служба могла упасть, держа границу), а самый низкий
    m_lowest = range().first;
    m_highest = range().second;
    m_watch.setConnection(bus());
    m_watch.setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(&m_watch, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &who) {
        m_watch.removeWatchedService(who);
        if (m_holders.remove(who)) {
            qCInfo(lcGpu, "видеочип: %s ушёл с шины — отпускаю", qPrintable(who));
            apply();
        }
    });
    apply();
}

void Gpu::HoldFast(bool on)
{
    const QString who = calledFromDBus() ? message().service() : QStringLiteral("naomid");
    if (on) {
        m_holders.insert(who);
        if (calledFromDBus() && !m_watch.watchedServices().contains(who))
            m_watch.addWatchedService(who);
    } else {
        m_holders.remove(who);
        m_watch.removeWatchedService(who);
    }
    apply();
}

void Gpu::holdTop(bool on)
{
    if (on == m_top)
        return;
    m_top = on;
    apply();
}

void Gpu::apply()
{
    const bool fast = m_top || !m_holders.isEmpty();
    if (m_lowest < 0)
        return;
    const qint64 hz = m_top ? m_highest : fast ? qMin(kFastHz, m_highest) : m_lowest;
    QFile f(QString::fromLatin1(kDir) + QLatin1String("min_freq"));
    if (!f.open(QIODevice::WriteOnly) || f.write(QByteArray::number(hz)) < 0) {
        qCWarning(lcGpu, "видеочип: min_freq %lld не записан: %s", hz, qPrintable(f.errorString()));
        return;
    }
    if (fast != prop("Fast").toBool() || m_top != m_topSet)
        qCInfo(lcGpu, "видеочип: не ниже %lld МГц%s", hz / 1000000, fast ? "" : " (своё)");
    m_topSet = m_top;
    set("Fast", fast);
}
