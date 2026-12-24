// naomid — заряд батареи (docs/BATTERY.md): держит заряд в коридоре по режиму, чтобы батарея на кабеле жила дольше.
// Nothing Phone (1): заряжает закрытая прошивка Qualcomm (ADSP). Служба просит её через файл battmgr_raw (правка
// ядра device/kernel/0001-qcom-battmgr-raw-property-access.patch). Рычагов три (проверены 2 декабря 2026):
//   заряжать — предел тока заряда наибольший (или 1,5 А при «медленной зарядке»);
//   держать  — предел тока заряда 0: телефон питается от кабеля, ток батареи около нуля;
//   спускать — вход от кабеля выключен: телефон живёт от батареи, пока заряд не опустится до верха коридора.
// Напряжение, ток и заводскую защиту от жары прошивка ведёт сама: перезарядить батарею отсюда нельзя.
// Без правки ядра файла нет — Available = false, служба только наблюдает.
// Кабель от компьютера: прошивка берёт 0,1 А — служба поднимает предел входного тока до 0,5 А (0,9 А, если мало).
// Проход — раз в 30 с и сразу, когда UPower сообщает о зарядке. Настройки — /var/lib/naomi/state/charge.conf.
#pragma once

#include "bus_object.h"

#include <QTimer>

class Charge : public BusObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.naomi.Phone.Charge")
    Q_PROPERTY(bool Available READ available)   // рычаг заряда есть (ядро с правкой)
    Q_PROPERTY(QString Mode READ mode)        // daily (75–80 %), dock (45–55 %), custom (Upper/Lower), off (до 100 %)
    Q_PROPERTY(int Upper READ upper)          // «Своё»: заряжать до
    Q_PROPERTY(int Lower READ lower)          // «Своё»: снова с
    Q_PROPERTY(bool Heat READ heat)           // жара: 40 °C — пауза до 37 °C; 35 °C полчаса на кабеле — верх 60 %
    Q_PROPERTY(bool LongPlug READ longPlug)   // трое суток на кабеле в «каждый день» — держать 45–55 %
    Q_PROPERTY(bool LongPlugActive READ longPlugActive)
    Q_PROPERTY(bool Calibrate READ calibrate) // раз в 30 дней один заряд до 100 %
    Q_PROPERTY(bool LowOff READ lowOff)       // выключить телефон на 3 % без кабеля
    Q_PROPERTY(bool Slow READ slow)           // медленная зарядка: не быстрее 1,5 А — меньше тепла
    Q_PROPERTY(bool FullOnce READ fullOnce)   // идёт «до 100 % один раз»
    // battery (без кабеля), charging, holding (заряд остановлен, телефон питается от кабеля), draining (выше
    // коридора: вход от кабеля выключен, пока заряд не спустится к верху), short (на кабеле, а заряд уходит: кабель не покрывает расход), hot (пауза:
    // жарко), full («один раз»), calibrating
    Q_PROPERTY(QString State READ state)
    Q_PROPERTY(bool Warm READ warm)           // тепло полчаса — верх снижен до 60 %
    Q_PROPERTY(int Stop READ stop)            // коридор сейчас: заряжать до…
    Q_PROPERTY(int Start READ start)          // …и снова с
    Q_PROPERTY(qlonglong LastFull READ lastFull)                 // когда последний раз был 100 % (с эпохи), 0 — не видела
    Q_PROPERTY(qlonglong NextCalibration READ nextCalibration)   // когда калибровка (0 — выключена или не нужна)

public:
    explicit Charge(QObject *parent = nullptr);
    ~Charge() override;   // служба уходит — заряд разрешить: без неё коридор вести некому
    // то же без службы: «naomid --charge-on» (ExecStopPost в naomid.service — на случай, если службу убили)
    static bool allowNow();

    bool available() const { return prop("Available").toBool(); }
    QString mode() const { return prop("Mode").toString(); }
    int upper() const { return prop("Upper").toInt(); }
    int lower() const { return prop("Lower").toInt(); }
    bool heat() const { return prop("Heat").toBool(); }
    bool longPlug() const { return prop("LongPlug").toBool(); }
    bool longPlugActive() const { return prop("LongPlugActive").toBool(); }
    bool calibrate() const { return prop("Calibrate").toBool(); }
    bool lowOff() const { return prop("LowOff").toBool(); }
    bool slow() const { return prop("Slow").toBool(); }
    bool fullOnce() const { return prop("FullOnce").toBool(); }
    QString state() const { return prop("State").toString(); }
    bool warm() const { return prop("Warm").toBool(); }
    int stop() const { return prop("Stop").toInt(); }
    int start() const { return prop("Start").toInt(); }
    qlonglong lastFull() const { return prop("LastFull").toLongLong(); }
    qlonglong nextCalibration() const { return prop("NextCalibration").toLongLong(); }

public slots:
    Q_SCRIPTABLE void SetMode(const QString &mode);
    // «Своё»: верх 50…100, низ 20…верх − 5 (режим — custom)
    Q_SCRIPTABLE void SetLimits(int upper, int lower);
    // heat, longplug, calibrate, lowoff, slow
    Q_SCRIPTABLE void SetOption(const QString &name, bool on);
    // «до 100 % один раз»: до отключения кабеля или 3 ч на 100 %; false — отменить
    Q_SCRIPTABLE void ChargeFull(bool on);
    // здоровье батареи: soh (%, оценка прошивки), cycles, resistanceMohm, voltageMaxMv, designMah, lastFull,
    // nextCalibration
    Q_SCRIPTABLE QVariantMap Health() const;

private slots:
    void onUPower(const QString &iface, const QVariantMap &changed, const QStringList &invalidated);

private:
    enum class Cal { None, Charge, Hold };   // калибровка: до 100 % → полчаса на 100 %

    void tick();
    void save();
    void setCal(Cal phase);
    enum class Lever { Charge, Hold, Drain };
    bool lever(Lever want, bool force = false);
    void pcInput(bool plugged, bool inputOn, int ma, qint64 now);

    QTimer m_timer, m_soon;
    QString m_raw;                   // файл рычага; пусто — рычага нет
    quint32 m_maxUa = 0;             // ток заряда «без ограничения» — что прошивка назвала пределом
    int m_leverState = -1;           // что просили последним (Lever и предел тока); −1 — ещё не просили
    bool m_drain = false;            // спускаемся к верху коридора
    int m_leverAge = 0;              // проходов с последней просьбы: раз в 10 повторяем (прошивка могла перезапуститься)
    bool m_allow = true;             // решение: заряжать
    int m_bandStop = -1;             // коридор прошлого прохода — чтобы заметить смену
    qint64 m_lastFull = 0, m_lastCal = 0;
    qint64 m_plugSince = 0;          // на кабеле с каких пор (0 — не на кабеле)
    Cal m_cal = Cal::None;
    qint64 m_calSince = 0;           // фаза Hold — с каких пор на 100 %
    bool m_fullSawPlug = false;      // «один раз»: кабель был — отключение заканчивает
    qint64 m_fullReachedAt = 0;      // «один раз»: когда дошёл до 100 %
    bool m_hot = false;
    qint64 m_warmSince = 0;          // теплее 35 °C на кабеле — с каких пор
    bool m_plugged = false;
    int m_level = -1;
    bool m_pcBoost = true;           // кабель от компьютера: поднимать предел входного тока (pcboost в charge.conf)
    quint32 m_pcUa = 0;              // какой предел держим (0 — не наш случай: блок, нет кабеля, компьютер не узнал)
    quint32 m_pcSaid = 0;            // о каком пределе уже написали в журнал
    qint64 m_pcSince = 0;            // с каких пор батарея отдаёт (на 0,5 А) или берёт лишнее (на 0,9 А)
    int m_lowTicks = 0;              // подряд на 3 % и ниже без кабеля
};
