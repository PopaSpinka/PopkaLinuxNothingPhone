#include "sensors.h"

#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcSensors, "naomid.sensors")

namespace {

const char SVC[] = "net.hadess.SensorProxy";
const char PATH[] = "/net/hadess/SensorProxy";
const char IFACE[] = "net.hadess.SensorProxy";
const qint64 MOVE_GAP_MS = 1000;   // «сдвинули» клиентам — не чаще раза в секунду
const QStringList KNOWN = {"orientation", "light", "motion"};
const int ACCEL_HOLD_MS = 5000;     // акселерометр не нужен — отпустить через 5 с (вдруг снова понадобится)
const qint64 ACCEL_GAP_MS = 2000;   // отпустили — занять снова не раньше чем через 2 с

} // namespace

Sensors::Sensors(QObject *parent)
    : BusObject("/org/naomi/Phone/Sensors", "org.naomi.Phone.Sensors", parent)
{
    m_clients.setConnection(bus());
    m_clients.setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    set("Orientation", "unknown");
    set("Light", -1);
    set("Motion", 0u);
    m_accelLater.setSingleShot(true);
    connect(&m_accelLater, &QTimer::timeout, this, [this] { syncAccel(true); });

    connect(&m_clients, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &who) {
        m_clients.removeWatchedService(who);
        if (m_wants.remove(who))
            update();
    });
    bus().connect(SVC, PATH, "org.freedesktop.DBus.Properties", "PropertiesChanged", this,
                  SLOT(onProxy(QString,QVariantMap,QStringList)));
    // прокси перезапустился — занятое пропало: занять заново, что нужно
    follow(SVC, [this] {
        m_serviceUp = true;
        m_accel = m_lightHeld = false;
        m_accelLater.stop();
        m_accelReleased.invalidate();
        update();
    });
}

Sensors::~Sensors()
{
    if (m_accel)
        bus().call(QDBusMessage::createMethodCall(SVC, PATH, IFACE, "ReleaseAccelerometer"), QDBus::NoBlock);
    if (m_lightHeld)
        bus().call(QDBusMessage::createMethodCall(SVC, PATH, IFACE, "ReleaseLight"), QDBus::NoBlock);
}

bool Sensors::wanted(const QString &name) const
{
    for (const QSet<QString> &w : m_wants)
        if (w.contains(name))
            return true;
    return false;
}

void Sensors::Watch(const QStringList &sensors)
{
    const QString who = calledFromDBus() ? message().service() : QString();
    QSet<QString> want;
    for (const QString &s : sensors) {
        if (KNOWN.contains(s))
            want.insert(s);
        else
            qCWarning(lcSensors, "нет такого датчика: %s", qPrintable(s));
    }
    if (want.isEmpty()) {
        m_wants.remove(who);
        m_clients.removeWatchedService(who);
    } else {
        m_wants[who] = want;
        if (!who.isEmpty() && !m_clients.watchedServices().contains(who))
            m_clients.addWatchedService(who);
    }
    update();
}

// занять или отпустить датчик у прокси; held меняется сразу — повторный вызов до ответа не шлёт просьбу дважды
void Sensors::claim(bool &held, bool want, const char *claimMethod, const char *releaseMethod)
{
    if (held == want)
        return;
    held = want;
    const QString method = QLatin1String(want ? claimMethod : releaseMethod);
    callAsync(SVC, PATH, IFACE, method, {}, [this, method, want, &held](const QDBusMessage &r) {
        if (r.type() == QDBusMessage::ErrorMessage) {
            qCWarning(lcSensors, "%s не принят: %s", qPrintable(method), qPrintable(r.errorMessage()));
            if (want)
                held = false;
            return;
        }
        if (!want)
            return;
        // начальные значения: прокси шлёт их только при изменении
        callAsync(SVC, PATH, "org.freedesktop.DBus.Properties", "GetAll", {QString::fromLatin1(IFACE)},
                  [this](const QDBusMessage &all) {
                      if (all.type() == QDBusMessage::ReplyMessage)
                          applyProxy(plainMap(all.arguments().value(0)));
                  });
    });
}

void Sensors::update()
{
    if (!m_serviceUp)
        return;
    const bool light = wanted("light");
    syncAccel();
    claim(m_lightHeld, light, "ClaimLight", "ReleaseLight");
    if (!wanted("orientation"))
        set("Orientation", "unknown");
    if (!light)
        set("Light", -1);
}

// timerFired — зовёт m_accelLater: срок ожидания вышел
void Sensors::syncAccel(bool timerFired)
{
    if (!m_serviceUp)
        return;
    const bool want = wanted("orientation") || wanted("motion");
    if (want == m_accel) {
        m_accelLater.stop();   // снова нужен, пока ждали отпускания (или не нужен, пока ждали занятия)
        return;
    }
    if (!want) {
        if (!timerFired) {
            if (!m_accelLater.isActive())
                m_accelLater.start(ACCEL_HOLD_MS);
            return;
        }
        claim(m_accel, false, "ClaimAccelerometer", "ReleaseAccelerometer");
        m_accelReleased.start();
        return;
    }
    if (m_accelReleased.isValid() && m_accelReleased.elapsed() < ACCEL_GAP_MS) {
        m_accelLater.start(int(ACCEL_GAP_MS - m_accelReleased.elapsed()));
        return;
    }
    m_accelLater.stop();
    claim(m_accel, true, "ClaimAccelerometer", "ReleaseAccelerometer");
}

void Sensors::onProxy(const QString &iface, const QVariantMap &changed, const QStringList &)
{
    if (iface == QLatin1String(IFACE))
        applyProxy(plainMap(changed));
}

void Sensors::applyProxy(const QVariantMap &props)
{
    if (props.contains("LightLevel") && m_lightHeld && wanted("light"))
        set("Light", qRound(props.value("LightLevel").toDouble()));
    bool pose = false;
    if (props.contains("AccelerometerOrientation")) {
        m_proxyOrientation = props.value("AccelerometerOrientation").toString();
        pose = true;
    }
    if (props.contains("AccelerometerTilt")) {
        m_proxyTilt = props.value("AccelerometerTilt").toString();
        pose = true;
    }
    if (pose && m_accel)
        applyPose();
}

// Положение: лежит (наклон face-up / face-down) — главнее; иначе сторона, что вверху: normal прокси — top-up.
// Любая смена положения или наклона — «сдвинули».
void Sensors::applyPose()
{
    QString pose = "unknown";
    if (m_proxyTilt == "face-up" || m_proxyTilt == "face-down")
        pose = m_proxyTilt;
    else if (m_proxyOrientation == "normal")
        pose = "top-up";
    else if (m_proxyOrientation == "bottom-up" || m_proxyOrientation == "left-up" || m_proxyOrientation == "right-up")
        pose = m_proxyOrientation;
    if (wanted("orientation"))
        set("Orientation", pose);
    if (wanted("motion") && (!m_lastMove.isValid() || m_lastMove.elapsed() >= MOVE_GAP_MS)) {
        m_lastMove.start();
        set("Motion", motion() + 1);
    }
}
