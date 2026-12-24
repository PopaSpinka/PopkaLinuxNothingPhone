#include "charge.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QLoggingCategory>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>

#include <algorithm>

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

Q_LOGGING_CATEGORY(lcCharge, "naomid.charge")

namespace {

const char BATTERY[] = "/sys/class/power_supply/qcom-battmgr-bat/";
// кабель: online или напряжение на входе. Одного online мало: когда вход выключен («спускать»), прошивка пишет
// online = 0, хотя кабель на месте (5,16 В); без кабеля напряжение — тысячные доли вольта
const char USB_ONLINE[] = "/sys/class/power_supply/qcom-battmgr-usb/online";
const char USB_VOLTAGE[] = "/sys/class/power_supply/qcom-battmgr-usb/voltage_now";
const qint64 CABLE_UV = 4000000;
// рычаги — свойства прошивки зарядки напрямую (правка ядра; замеры — docs/BATTERY.md, «Опыт»):
//   "bat set 10 <мкА>" — предел тока заряда (BATT_CHG_CTRL_LIM): 0 — не заряжать, телефон питается от кабеля;
//   "bat get 11" — наибольший предел (BATT_CHG_CTRL_LIM_MAX, 6,5 А);
//   "usb set 17 <0|1>" — вход от кабеля (USB_CHARGE_ENABLE, добавлено Nothing): 0 — телефон живёт от батареи
const char RAW_DIR[] = "/sys/bus/auxiliary/devices";
const char RAW_NAME[] = "battmgr_raw";
const int PROP_LIMIT = 10, PROP_LIMIT_MAX = 11, PROP_USB_ENABLE = 17;
// кабель от компьютера (порт SDP; стол на Raspberry Pi): прошивка сама берёт 0,1 А и ждёт, что после знакомства с
// компьютером предел поднимет Linux, — в нашем ядре некому, телефон на таком кабеле садился (опыт 14 декабря 2026,
// docs/BATTERY.md). "usb set 5 <мкА>" — предел входного тока (USB_INPUT_CURR_LIMIT); больше 0,9 А прошивка не даёт.
// Берём 0,5 А (положено любому порту USB 2); 0,9 А — только пока батарея на 0,5 А всё равно отдаёт
const int PROP_USB_ICL = 5;
const char USB_TYPE[] = "/sys/class/power_supply/qcom-battmgr-usb/usb_type";
const char USB_ICL[] = "/sys/class/power_supply/qcom-battmgr-usb/input_current_limit";
const char UDC_DIR[] = "/sys/class/udc";
const quint32 PC_UA = 500000, PC_MORE_UA = 900000;
const int PC_SHORT_MA = -30, PC_SHORT_S = 60;     // на 0,5 А батарея отдаёт минуту — просить 0,9 А
const int PC_SPARE_MA = 450, PC_SPARE_S = 300;    // на 0,9 А в батарею уходит лишнее 5 минут — хватит и 0,5 А
const quint32 SLOW_UA = 1500000;       // «медленная зарядка»: не быстрее 1,5 А (треть ёмкости в час)
const char STORE[] = "/var/lib/naomi/state/charge.conf";
const char UPOWER[] = "org.freedesktop.UPower";
const char DISPLAY_DEVICE[] = "/org/freedesktop/UPower/devices/DisplayDevice";

const int TICK_MS = 30000;
// жара (docs/BATTERY.md): 35 °C на кабеле полчаса — верх 60 %, спадает ниже 33 °C; 40 °C — пауза до 37 °C
const double WARM_C = 35, WARM_OFF_C = 33, HOT_C = 40, COOL_C = 37;
const int WARM_S = 1800, WARM_UP = 60;
const int FULL_HOLD_S = 3 * 3600;      // «один раз»: на 100 % на кабеле не дольше 3 ч
const int CAL_EVERY_S = 30 * 86400;    // калибровка: раз в 30 дней один заряд до 100 %…
const int CAL_HOLD_S = 1800;           // …и полчаса на нём
const double CAL_MAX_C = 35;           // только в прохладе
const int LONG_PLUG_S = 3 * 86400;     // «долго на кабеле»: трое суток без отключения
const int LOW_OFF = 3;
const int ALWAYS_CHARGE = 15;          // страховка: ниже — заряжать, что бы ни решили правила

struct Limits
{
    int up, lo;
};
const Limits DOCK{55, 45};

QByteArray readSys(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll().trimmed() : QByteArray();
}

qint64 sysNum(const QString &path, qint64 fallback = 0)
{
    bool ok = false;
    const qint64 v = readSys(path).toLongLong(&ok);
    return ok ? v : fallback;
}

bool writeSys(const QString &path, const QByteArray &value)
{
    QFile f(path);
    return f.open(QIODevice::WriteOnly | QIODevice::Unbuffered) && f.write(value) == value.size();
}

// просьба прошивке: "bat set 10 0", "usb set 17 1"…
bool rawSet(const QString &raw, const char *kind, int prop, quint32 value)
{
    return writeSys(raw, QByteArray(kind) + " set " + QByteArray::number(prop) + " " + QByteArray::number(value));
}

double uptimeS()
{
    return readSys("/proc/uptime").split(' ').value(0).toDouble();
}

// systemd следит, что служба жива (WatchdogSec в naomid.service): зависнет с остановленным зарядом — её перезапустят
void watchdogPing()
{
    const QByteArray path = qgetenv("NOTIFY_SOCKET");
    if (path.isEmpty() || path.size() >= int(sizeof(sockaddr_un::sun_path)))
        return;
    const int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (fd < 0)
        return;
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    memcpy(addr.sun_path, path.constData(), size_t(path.size()));
    if (addr.sun_path[0] == '@')
        addr.sun_path[0] = '\0';
    const char msg[] = "WATCHDOG=1";
    sendto(fd, msg, sizeof(msg) - 1, MSG_NOSIGNAL, reinterpret_cast<sockaddr *>(&addr),
           socklen_t(offsetof(sockaddr_un, sun_path) + size_t(path.size())));
    close(fd);
}

QString rawPath()
{
    const QDir dir(RAW_DIR);
    for (const QString &d : dir.entryList({"pmic_glink.power-supply.*"}, QDir::Dirs)) {
        const QString path = dir.filePath(d + "/" + RAW_NAME);
        if (QFile::exists(path))
            return path;
    }
    return {};
}

// компьютер на том конце кабеля нас узнал (до этого по правилам USB брать больше 0,1 А нельзя)
bool pcConfigured()
{
    if (!readSys(USB_TYPE).contains("[SDP]"))
        return false;
    const QDir dir(UDC_DIR);
    for (const QString &d : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        if (readSys(dir.filePath(d + "/state")) == "configured")
            return true;
    return false;
}

quint32 rawMax(const QString &raw)
{
    if (!writeSys(raw, QByteArray("bat get ") + QByteArray::number(PROP_LIMIT_MAX)))
        return 0;
    return readSys(raw).split(' ').value(0).toUInt();
}

} // namespace

bool Charge::allowNow()
{
    const QString raw = rawPath();
    if (raw.isEmpty())
        return true;   // рычага нет — заряд и так никто не останавливал
    const quint32 maxUa = rawMax(raw);
    if (!maxUa)
        return false;
    const bool input = rawSet(raw, "usb", PROP_USB_ENABLE, 1);
    return rawSet(raw, "bat", PROP_LIMIT, maxUa) && input;
}

Charge::Charge(QObject *parent)
    : BusObject("/org/naomi/Phone/Charge", "org.naomi.Phone.Charge", parent)
{
    QSettings s(QLatin1String(STORE), QSettings::IniFormat);
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    QString mode = s.value("mode", "daily").toString();
    if (mode != "daily" && mode != "dock" && mode != "custom" && mode != "off")
        mode = "daily";
    set("Mode", mode);
    set("Upper", s.value("upper", 70).toInt());
    set("Lower", s.value("lower", 60).toInt());
    set("Heat", s.value("heat", true).toBool());
    set("LongPlug", s.value("longplug", true).toBool());
    set("LongPlugActive", false);
    set("Calibrate", s.value("calibrate", true).toBool());
    set("LowOff", s.value("lowoff", true).toBool());
    set("Slow", s.value("slow", false).toBool());
    set("FullOnce", false);
    set("State", "battery");
    set("Warm", false);
    set("Stop", 100);
    set("Start", 0);
    m_lastFull = s.value("lastFull", 0).toLongLong();
    // калибровке отсчёт — с первого запуска службы, а не «давно не было»
    m_lastCal = s.value("lastCal", now).toLongLong();
    m_plugSince = s.value("plugSince", 0).toLongLong();   // пережить перезапуск службы: трое суток считаются дальше
    m_plugged = m_plugSince > 0;
    m_pcBoost = s.value("pcboost", true).toBool();   // выключатель без экрана: pcboost=false в charge.conf
    set("LastFull", m_lastFull);
    set("NextCalibration", qlonglong(0));

    // рычаг заряда: есть только на ядре с правкой
    m_raw = rawPath();
    if (!m_raw.isEmpty())
        m_maxUa = rawMax(m_raw);
    if (!m_raw.isEmpty() && m_maxUa == 0) {
        qCWarning(lcCharge, "прошивка не назвала предел тока заряда — управлять зарядом не буду");
        m_raw.clear();
    }
    set("Available", !m_raw.isEmpty());
    if (m_raw.isEmpty())
        qCInfo(lcCharge, "управления зарядом нет (ядро без правки battmgr_raw): только наблюдаю");
    else
        qCInfo(lcCharge, "управление зарядом есть: предел тока %u мА", m_maxUa / 1000);
    if (!s.contains("lastCal"))
        save();

    m_timer.setInterval(TICK_MS);
    connect(&m_timer, &QTimer::timeout, this, &Charge::tick);
    m_timer.start();
    m_soon.setSingleShot(true);
    m_soon.setInterval(1000);   // UPower шлёт пачку изменений — один проход после неё
    connect(&m_soon, &QTimer::timeout, this, &Charge::tick);
    bus().connect(UPOWER, DISPLAY_DEVICE, "org.freedesktop.DBus.Properties", "PropertiesChanged", this,
                  SLOT(onUPower(QString,QVariantMap,QStringList)));
    QMetaObject::invokeMethod(this, &Charge::tick, Qt::QueuedConnection);
}

Charge::~Charge()
{
    lever(Lever::Charge, true);
}

void Charge::onUPower(const QString &, const QVariantMap &changed, const QStringList &)
{
    if (changed.contains("State") || changed.contains("Percentage"))
        m_soon.start();
}

void Charge::save()
{
    QSettings s(QLatin1String(STORE), QSettings::IniFormat);
    s.setValue("mode", mode());
    s.setValue("upper", upper());
    s.setValue("lower", lower());
    s.setValue("heat", heat());
    s.setValue("longplug", longPlug());
    s.setValue("calibrate", calibrate());
    s.setValue("lowoff", lowOff());
    s.setValue("slow", slow());
    s.setValue("lastFull", m_lastFull);
    s.setValue("lastCal", m_lastCal);
    s.setValue("plugSince", m_plugSince);
}

void Charge::setCal(Cal phase)
{
    static const char *const names[] = {"нет", "заряд до 100 %", "полчаса на 100 %"};
    if (phase == m_cal)
        return;
    m_cal = phase;
    qCInfo(lcCharge, "калибровка: %s", names[int(phase)]);
}

// попросить прошивку: заряжать, держать или спускать (см. charge.h). Просьба повторяется раз в 10 проходов и по
// force: прошивка могла перезапуститься и забыть
bool Charge::lever(Lever want, bool force)
{
    if (m_raw.isEmpty())
        return false;
    const quint32 limit = want != Lever::Charge ? 0 : slow() ? std::min(SLOW_UA, m_maxUa) : m_maxUa;
    const int key = int(want) * 2 + (limit == SLOW_UA ? 1 : 0);
    if (!force && m_leverState == key && ++m_leverAge < 10)
        return true;
    // сначала то, что безопаснее: вход от кабеля включаем раньше, чем меняем предел; выключаем — после
    bool ok = true;
    if (want != Lever::Drain)
        ok = rawSet(m_raw, "usb", PROP_USB_ENABLE, 1) && ok;
    ok = rawSet(m_raw, "bat", PROP_LIMIT, limit) && ok;
    if (want == Lever::Drain)
        ok = rawSet(m_raw, "usb", PROP_USB_ENABLE, 0) && ok;
    if (!ok) {
        qCWarning(lcCharge, "прошивка не приняла просьбу о заряде");
        m_leverState = -1;
        return false;
    }
    if (m_leverState != key) {
        static const char *const names[] = {"заряжать", "держать: питание от кабеля, батарея отдыхает",
                                            "спускать: вход от кабеля выключен"};
        qCInfo(lcCharge, "заряд: %s%s", names[int(want)], want == Lever::Charge && limit == SLOW_UA ? " (не быстрее 1,5 А)" : "");
    }
    m_leverState = key;
    m_leverAge = 0;
    return true;
}

// кабель от компьютера: поднять предел входного тока (см. PC_UA). Прошивка сбрасывает его при каждом подключении —
// сверяем каждый проход, просим только при расхождении
void Charge::pcInput(bool plugged, bool inputOn, int ma, qint64 now)
{
    if (m_raw.isEmpty() || !m_pcBoost || !plugged || !inputOn || !pcConfigured()) {
        m_pcUa = 0;
        m_pcSince = 0;
        return;
    }
    if (!m_pcUa)
        m_pcUa = PC_UA;
    // ступень: вверх, если батарея отдаёт; вниз, если в неё уходит больше, чем разница ступеней
    const bool want = m_pcUa == PC_UA ? ma < PC_SHORT_MA : ma > PC_SPARE_MA;
    if (!want)
        m_pcSince = 0;
    else if (!m_pcSince)
        m_pcSince = now;
    else if (now - m_pcSince >= (m_pcUa == PC_UA ? PC_SHORT_S : PC_SPARE_S)) {
        m_pcUa = m_pcUa == PC_UA ? PC_MORE_UA : PC_UA;
        m_pcSince = 0;
    }
    if (sysNum(USB_ICL) == m_pcUa)
        return;
    if (!rawSet(m_raw, "usb", PROP_USB_ICL, m_pcUa)) {
        qCWarning(lcCharge, "прошивка не приняла предел входного тока");
        return;
    }
    if (m_pcSaid != m_pcUa)
        qCInfo(lcCharge, "кабель от компьютера: беру до %u мА%s", m_pcUa / 1000,
               m_pcUa == PC_MORE_UA ? " (на 500 мА батарея отдавала)" : "");
    m_pcSaid = m_pcUa;
}

void Charge::tick()
{
    watchdogPing();
    const QString b = BATTERY;
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    const int level = int(sysNum(b + "capacity", -1));
    if (level < 0)
        return;   // нет батареи — нечего вести
    const bool plugged = readSys(USB_ONLINE) == "1" || sysNum(USB_VOLTAGE) > CABLE_UV;
    const double tempC = sysNum(b + "temp") / 10.0;
    const int ma = int(sysNum(b + "current_now") / 1000);   // + заряд, − разряд

    // кабель вынули или вставили
    const bool justPlugged = plugged && !m_plugged;
    if (m_plugged && !plugged) {
        if (fullOnce() && m_fullSawPlug) {
            set("FullOnce", false);
            m_fullReachedAt = 0;
        }
        if (m_cal == Cal::Hold)   // дошла до 100 % — калибровка засчитана
            m_lastCal = now;
        setCal(Cal::None);        // не дошла — в другой раз
        m_plugSince = 0;
        save();
    }
    if (justPlugged || (plugged && !m_plugSince)) {
        m_plugSince = now;
        save();
    }
    m_plugged = plugged;
    if (plugged && fullOnce())
        m_fullSawPlug = true;
    if (level >= 100 && (m_level < 100 || m_lastFull == 0)) {
        m_lastFull = now;
        save();
    }

    // «один раз»: на 100 % на кабеле — не дольше 3 ч
    if (fullOnce() && plugged && level >= 100) {
        if (!m_fullReachedAt)
            m_fullReachedAt = now;
        if (now - m_fullReachedAt >= FULL_HOLD_S) {
            qCInfo(lcCharge, "«один раз»: 3 ч на 100 %%, назад к режиму");
            set("FullOnce", false);
            m_fullReachedAt = 0;
        }
    }

    const QString m = mode();
    Limits band = m == "dock" ? DOCK : m == "custom" ? Limits{upper(), lower()} : m == "off" ? Limits{100, 0} : Limits{80, 75};

    // долго на кабеле: «каждый день» превращается в «на кабеле», пока кабель не вынут
    const bool longNow = longPlug() && m == "daily" && plugged && now - m_plugSince >= LONG_PLUG_S;
    if (longNow && !longPlugActive())
        qCInfo(lcCharge, "трое суток на кабеле — держу %d–%d %%", DOCK.lo, DOCK.up);
    set("LongPlugActive", longNow);
    if (longNow)
        band = DOCK;

    // калибровка: раз в 30 дней, если есть предел, — когда телефон сам окажется на кабеле
    const bool calOn = calibrate() && band.up < 100 && available();
    const qint64 due = std::max(m_lastFull, m_lastCal) + CAL_EVERY_S;
    set("NextCalibration", calOn ? due : qlonglong(0));
    if (m_cal == Cal::None && calOn && now >= due && plugged && !fullOnce())
        setCal(Cal::Charge);
    if (m_cal == Cal::Charge && plugged && level >= 100) {
        m_calSince = now;
        setCal(Cal::Hold);
    }
    if (m_cal == Cal::Hold && now - m_calSince >= CAL_HOLD_S) {
        qCInfo(lcCharge, "калибровка: готово");
        m_lastCal = m_lastFull = now;
        setCal(Cal::None);
        save();
    }

    // жара
    bool warmNow = false;
    if (heat()) {
        if (tempC >= HOT_C)
            m_hot = true;
        else if (tempC <= COOL_C)
            m_hot = false;
        if (plugged && tempC >= WARM_C) {
            if (!m_warmSince)
                m_warmSince = now;
        } else if (!plugged || tempC < WARM_OFF_C) {
            m_warmSince = 0;
        }
        warmNow = m_warmSince && now - m_warmSince >= WARM_S;
    } else {
        m_hot = false;
        m_warmSince = 0;
    }

    const bool toFull = fullOnce() || m_cal != Cal::None;
    if (toFull) {
        band = Limits{100, 0};
    } else if (warmNow && band.up > WARM_UP) {
        band.up = WARM_UP;
        band.lo = std::min(band.lo, WARM_UP - 5);
    }

    // решение: заряжать или нет. Внутри коридора — как было (гистерезис); кабель только вставили или коридор сменился —
    // заряжать, если ниже верха
    if (!plugged || band.up >= 100)
        m_allow = true;   // без кабеля заряд всегда разрешён: вставят кабель при мёртвой службе — зарядится
    else if (justPlugged || band.up != m_bandStop)
        m_allow = level < band.up;
    else if (level >= band.up)
        m_allow = false;
    else if (level <= band.lo)
        m_allow = true;
    m_bandStop = band.up;
    bool allow = m_allow;
    if (m_cal == Cal::Charge && tempC >= CAL_MAX_C && level < 100)
        allow = false;   // калибровка — только в прохладе: ждать
    if (m_hot && plugged)
        allow = false;
    if (level <= ALWAYS_CHARGE)
        allow = true;
    // выше коридора (сняли с 90 % и поставили «на кабеле») — спускаться от батареи до верха: иначе на питании от
    // кабеля заряд так и стоял бы высоко. Начинаем от +2 %, заканчиваем на верхе
    if (!plugged || allow || band.up >= 100 || level <= band.up)
        m_drain = false;
    else if (level >= band.up + 2)
        m_drain = true;
    lever(allow ? Lever::Charge : m_drain ? Lever::Drain : Lever::Hold, justPlugged);
    if (justPlugged || !plugged)
        m_pcSaid = 0;
    pcInput(plugged, allow || !m_drain, ma, now);

    set("Stop", band.up);
    set("Start", band.lo);
    set("Warm", warmNow);
    set("LastFull", m_lastFull);

    QString st;
    if (!plugged)
        st = "battery";
    else if (m_hot)
        st = "hot";
    else if (fullOnce())
        st = "full";
    else if (m_cal != Cal::None)
        st = "calibrating";
    else if (!available())
        st = ma > 30 ? "charging" : "holding";
    else if (!allow)
        st = m_drain ? "draining" : "holding";
    else if (ma < -150)   // заряд разрешён, а батарея отдаёт: кабель слабее расхода
        st = "short";
    else
        st = level >= band.up ? "holding" : "charging";
    set("State", st);

    // выключить на 3 % без кабеля — два прохода подряд, не в первые 2 мин после загрузки
    m_lowTicks = lowOff() && !plugged && level <= LOW_OFF ? m_lowTicks + 1 : 0;
    if (m_lowTicks >= 2 && uptimeS() > 120) {
        qCWarning(lcCharge, "заряд %d %% без кабеля — выключаю телефон", level);
        m_lowTicks = -1000;   // один раз
        QProcess::startDetached("systemctl", {"poweroff"});
    }
    m_level = level;
}

void Charge::SetMode(const QString &m)
{
    if (m != "daily" && m != "dock" && m != "custom" && m != "off")
        return;
    set("Mode", m);
    save();
    tick();
}

void Charge::SetLimits(int up, int lo)
{
    up = std::clamp(up, 50, 100);
    lo = std::clamp(lo, 20, up - 5);
    set("Upper", up);
    set("Lower", lo);
    set("Mode", "custom");
    save();
    tick();
}

void Charge::SetOption(const QString &name, bool on)
{
    static const QHash<QString, QString> props = {
        {"heat", "Heat"}, {"longplug", "LongPlug"}, {"calibrate", "Calibrate"}, {"lowoff", "LowOff"}, {"slow", "Slow"}};
    const QString p = props.value(name);
    if (p.isEmpty())
        return;
    set(p, on);
    save();
    tick();
}

void Charge::ChargeFull(bool on)
{
    set("FullOnce", on);
    m_fullSawPlug = on && m_plugged;
    m_fullReachedAt = 0;
    qCInfo(lcCharge, on ? "«до 100 %% один раз»" : "«один раз» — отменено");
    tick();
}

QVariantMap Charge::Health() const
{
    const QString b = BATTERY;
    // ёмкость по паспорту ядро не отдаёт (charge_full_design пуст) — она есть в названии батареи: «…_4500MAH_…»
    qint64 designMah = sysNum(b + "charge_full_design") / 1000;
    if (designMah <= 0) {
        static const QRegularExpression re("(\\d{3,5})MAH", QRegularExpression::CaseInsensitiveOption);
        designMah = re.match(QString::fromLatin1(readSys(b + "model_name"))).captured(1).toLongLong();
    }
    return {
        {"soh", sysNum(b + "state_of_health")},
        {"cycles", sysNum(b + "cycle_count")},
        {"resistanceMohm", (sysNum(b + "internal_resistance") + 500) / 1000},
        {"voltageMaxMv", sysNum(b + "voltage_max") / 1000},
        {"designMah", designMah},
        {"lastFull", m_lastFull},
        {"nextCalibration", nextCalibration()},
    };
}
