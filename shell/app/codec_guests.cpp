#include "codec_guests.h"

#include <QDBusConnection>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcCodec, "naomi.stream")

CodecGuests::CodecGuests(QObject *parent)
    : QObject(parent)
    , m_watch(new QDBusServiceWatcher(this))
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    m_watch->setConnection(bus);
    m_watch->setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(m_watch, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &guest) {
        if (m_loads.contains(guest))
            qCInfo(lcCodec, "гость кодека %s ушёл с шины", qPrintable(guest));
        set(guest, 0);
    });
    if (!bus.registerObject(QStringLiteral("/codec"), this, QDBusConnection::ExportScriptableSlots)
        || !bus.registerService(QStringLiteral("org.naomi.Codec")))
        qCWarning(lcCodec, "org.naomi.Codec на сессионной шине: не занять (%s) — гостям кодека места не будет",
                  qPrintable(bus.lastError().message()));
}

void CodecGuests::Guest(int load)
{
    const QString guest = calledFromDBus() ? message().service() : QString();
    if (guest.isEmpty())
        return;
    set(guest, qBound(0, load, 1958400));
}

void CodecGuests::set(const QString &guest, int load)
{
    if (m_loads.value(guest) == load)
        return;
    if (load > 0) {
        if (!m_loads.contains(guest))
            m_watch->addWatchedService(guest);
        m_loads.insert(guest, load);
    } else {
        m_loads.remove(guest);
        m_watch->removeWatchedService(guest);
    }
    int total = 0;
    for (int l : std::as_const(m_loads))
        total += l;
    qCInfo(lcCodec, "гость кодека %s: %d блоков/с; гостям всего %d", qPrintable(guest), load, total);
    if (total != m_load) {
        m_load = total;
        emit loadChanged(total);
    }
}
