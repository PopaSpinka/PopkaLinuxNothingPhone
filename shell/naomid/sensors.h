// naomid — датчики: положение телефона (для автоповорота), освещённость (для автояркости) и движение (для AOD:
// телефон сдвинули — экран выходит из малого питания, docs/SHELL.md, «AOD»).
// Источник — iio-sensor-proxy (net.hadess.SensorProxy на системной шине): в Nura он получает датчики Qualcomm от
// сопроцессора ADSP через libssc. (В LinuxPhone источником был sensorfwd Ubuntu Touch — свой протокол по сокету.)
// Датчик работает, только пока он кому-то нужен: клиент говорит Watch(["light", "orientation"]), Watch([]) —
// ничего не нужно; клиент пропал с шины — его просьба снимается. Оболочка при погашенном экране просит пустой
// список — датчики стоят (ReleaseLight / ReleaseAccelerometer), сопроцессор спит.
// Движение: сырого ускорения iio-sensor-proxy не отдаёт — «сдвинули» считается по смене положения или наклона
// (AccelerometerOrientation, AccelerometerTilt). Это грубее прежних 50 mG: лёгкий толчок лежащего телефона
// не заметит, взяли в руку — заметит.
#pragma once

#include "bus_object.h"

#include <QDBusContext>
#include <QDBusServiceWatcher>
#include <QElapsedTimer>
#include <QHash>
#include <QSet>
#include <QTimer>

class Sensors : public BusObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.naomi.Phone.Sensors")
    // top-up — обычно (верх телефона вверху), left-up, right-up — боком (вверху левый / правый край),
    // bottom-up — вверх ногами, face-up / face-down — лежит, unknown — не знаю или датчик не включён
    Q_PROPERTY(QString Orientation READ orientation)
    Q_PROPERTY(int Light READ light)   // освещённость, люкс; −1 — датчик не включён
    Q_PROPERTY(uint Motion READ motion)   // сколько раз сдвинули с запуска службы (не чаще раза в секунду)

public:
    explicit Sensors(QObject *parent = nullptr);
    ~Sensors() override;

    QString orientation() const { return prop("Orientation").toString(); }
    int light() const { return prop("Light").toInt(); }
    uint motion() const { return prop("Motion").toUInt(); }

public slots:
    // какие датчики нужны тому, кто зовёт: "orientation", "light", "motion"; заменяет его прошлую просьбу
    Q_SCRIPTABLE void Watch(const QStringList &sensors);

private slots:
    void onProxy(const QString &iface, const QVariantMap &changed, const QStringList &invalidated);

private:
    void update();                       // занять нужные датчики, отпустить ненужные
    void syncAccel(bool timerFired = false);   // акселерометр: занять сразу (или после паузы), отпустить — позже
    void claim(bool &held, bool want, const char *claimMethod, const char *releaseMethod);
    void applyProxy(const QVariantMap &props);
    void applyPose();                    // положение из Orientation и Tilt прокси
    bool wanted(const QString &name) const;

    QHash<QString, QSet<QString>> m_wants;   // клиент (уникальное имя на шине) → нужные датчики
    QDBusServiceWatcher m_clients;
    bool m_serviceUp = false;
    bool m_accel = false, m_lightHeld = false;   // датчик занят у прокси
    QString m_proxyOrientation = QStringLiteral("undefined"), m_proxyTilt = QStringLiteral("undefined");
    QElapsedTimer m_lastMove;
    // Акселерометр у прокси не дёргаем: libssc падает, если его отпустили и почти сразу заняли (6 декабря 2026,
    // видео браузера на весь экран и обратно). Отпускаем через ACCEL_HOLD_MS после того, как он стал не нужен;
    // занимаем не раньше ACCEL_GAP_MS после отпускания
    QTimer m_accelLater;
    QElapsedTimer m_accelReleased;
};
