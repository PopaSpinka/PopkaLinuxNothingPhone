#include "cell.h"

#include <QDBusArgument>
#include <QDir>
#include <QLoggingCategory>
#include <QSettings>

Q_LOGGING_CATEGORY(lcCell, "naomid.cell")

namespace {

const char MM[] = "org.freedesktop.ModemManager1";
const char ROOT[] = "/org/freedesktop/ModemManager1";
const char MODEM_IFACE[] = "org.freedesktop.ModemManager1.Modem";
const char GPP_IFACE[] = "org.freedesktop.ModemManager1.Modem.Modem3gpp";
const char PROPS[] = "org.freedesktop.DBus.Properties";
const char OBJECTS[] = "org.freedesktop.DBus.ObjectManager";
const char STORE[] = "/var/lib/naomi/state/cell.conf";

// MMModemState: -1 failed, 0 unknown, 1 initializing, 2 locked, 3 disabled, 4 disabling, 5 enabling, 6 enabled,
// 7 searching, 8 registered, 9 disconnecting, 10 connecting, 11 connected
// MMModemStateFailedReason: 0 none, 1 unknown, 2 sim-missing, 3 sim-error, …
// MMModem3gppRegistrationState: 0 idle, 1 home, 2 searching, 3 denied, 4 unknown, 5 roaming, …
const int kStateFailed = -1, kStateDisabled = 3, kStateSearching = 7, kStateRegistered = 8;
const uint kFailedSimMissing = 2, kFailedSimError = 3;

// «(ub)» — сила сигнала: проценты и «свежая»
int signalPercent(const QVariant &v)
{
    const QDBusArgument arg = v.value<QDBusArgument>();
    uint percent = 0;
    bool recent = false;
    if (arg.currentType() == QDBusArgument::StructureType) {
        arg.beginStructure();
        arg >> percent >> recent;
        arg.endStructure();
    }
    return int(qMin(percent, 100u));
}

} // namespace

Cell::Cell(QObject *parent)
    : BusObject("/org/naomi/Phone/Cell", "org.naomi.Phone.Cell", parent)
{
    set("State", "off");
    set("Strength", 0);
    set("Operator", QString());
    set("Enabled", QSettings(QLatin1String(STORE), QSettings::IniFormat).value("enabled", true).toBool());

    m_refresh.setSingleShot(true);
    m_refresh.setInterval(100);
    connect(&m_refresh, &QTimer::timeout, this, &Cell::refresh);
    bus().connect(MM, ROOT, OBJECTS, "InterfacesAdded", this, SLOT(onObjects()));
    bus().connect(MM, ROOT, OBJECTS, "InterfacesRemoved", this, SLOT(onObjects()));
    follow(MM, [this] { findModem(); });
}

void Cell::onObjects()
{
    findModem();
}

void Cell::none(const QString &state)
{
    set("State", state);
    set("Strength", 0);
    set("Operator", QString());
}

// первый модем среди объектов ModemManager; его свойства слушаем по его пути
void Cell::findModem()
{
    callAsync(MM, ROOT, OBJECTS, "GetManagedObjects", {}, [this](const QDBusMessage &r) {
        QString found;
        if (r.type() == QDBusMessage::ReplyMessage) {
            const QDBusArgument arg = r.arguments().value(0).value<QDBusArgument>();
            QMap<QDBusObjectPath, QMap<QString, QVariantMap>> objects;
            arg >> objects;
            for (auto it = objects.cbegin(); it != objects.cend(); ++it)
                if (it.value().contains(QLatin1String(MODEM_IFACE)) && (found.isEmpty() || it.key().path() < found))
                    found = it.key().path();
        }
        if (found != m_modem) {
            if (!m_modem.isEmpty())
                bus().disconnect(MM, m_modem, PROPS, "PropertiesChanged", this,
                                 SLOT(onChanged(QString,QVariantMap,QStringList)));
            m_modem = found;
            if (!m_modem.isEmpty())
                bus().connect(MM, m_modem, PROPS, "PropertiesChanged", this,
                              SLOT(onChanged(QString,QVariantMap,QStringList)));
            qCInfo(lcCell, "модем: %s", m_modem.isEmpty() ? "нет" : qPrintable(m_modem));
        }
        if (m_modem.isEmpty())
            none("off");
        else
            refresh();
    });
}

void Cell::onChanged(const QString &, const QVariantMap &changed, const QStringList &)
{
    if (changed.size() == 1 && changed.contains("SignalQuality"))   // меняется часто — сразу, без перечитывания
        setLevel("Strength", signalPercent(changed.value("SignalQuality")));
    else
        m_refresh.start();
}

void Cell::refresh()
{
    if (m_modem.isEmpty())
        return;
    const QString modem = m_modem;
    callAsync(MM, modem, PROPS, "GetAll", {QString::fromLatin1(MODEM_IFACE)}, [this, modem](const QDBusMessage &r) {
        if (modem != m_modem || r.type() != QDBusMessage::ReplyMessage)
            return;
        // SignalQuality — структура: plainMap её не разворачивает, читаем из сырого ответа
        QVariantMap raw;
        r.arguments().value(0).value<QDBusArgument>() >> raw;
        const int state = raw.value("State").toInt();
        const uint failed = raw.value("StateFailedReason").toUInt();
        if (state == kStateFailed) {
            none(failed == kFailedSimMissing || failed == kFailedSimError ? "nosim" : "unknown");
            return;
        }
        // модем не в том состоянии, что выбрано (перезагрузка: он поднимается включённым), — поставить; ответ
        // придёт сменой свойств — перечитаем
        const bool on = state > kStateDisabled + 1;
        if (state >= kStateDisabled && on != enabled() && (state == kStateDisabled || state >= 6))
            apply();
        if (state <= kStateDisabled + 1) {   // выключен, заблокирован или выключается
            none(state == 2 ? "nosim" : "off");
            return;
        }
        setLevel("Strength", signalPercent(raw.value("SignalQuality")));
        callAsync(MM, modem, PROPS, "GetAll", {QString::fromLatin1(GPP_IFACE)}, [this, modem, state](const QDBusMessage &g) {
            if (modem != m_modem)
                return;
            const QVariantMap gpp = g.type() == QDBusMessage::ReplyMessage ? plainMap(g.arguments().value(0))
                                                                           : QVariantMap();
            const uint reg = gpp.value("RegistrationState", 4u).toUInt();
            set("State", reg == 1 ? "registered" : reg == 5 ? "roaming" : reg == 3 ? "denied"
                       : reg == 2 || state == kStateSearching ? "searching"
                       : state >= kStateRegistered ? "registered" : reg == 0 ? "unregistered" : "unknown");
            set("Operator", gpp.value("OperatorName").toString());
        });
    });
}

void Cell::SetEnabled(bool on)
{
    if (on != enabled()) {
        QDir().mkpath(QStringLiteral("/var/lib/naomi/state"));
        QSettings(QLatin1String(STORE), QSettings::IniFormat).setValue("enabled", on);
        set("Enabled", on);
        qCInfo(lcCell, "модем: %s", on ? "включён" : "выключен (не ищет сеть)");
    }
    apply();
}

void Cell::apply()
{
    if (m_modem.isEmpty())
        return;
    const bool on = enabled();
    callAsync(MM, m_modem, MODEM_IFACE, "Enable", {on}, [this, on](const QDBusMessage &r) {
        if (r.type() == QDBusMessage::ErrorMessage)
            qCWarning(lcCell, "модем: Enable(%d) не принят: %s", on, qPrintable(r.errorMessage()));
        m_refresh.start();
    });
}
