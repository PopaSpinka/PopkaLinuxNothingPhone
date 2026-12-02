#include "system_stats.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QProcess>
#include <QRegularExpression>
#include <QScreen>
#include <QTextStream>
#include <qpa/qplatformscreen.h>

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <sys/utsname.h>
#include <thread>

namespace {

QString readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromLatin1(f.readAll()) : QString();
}

// вид сети по имени интерфейса: wlan — Wi-Fi, usb/rndis — кабель разработчика, rmnet — мобильная
QString kindOf(const QString &iface)
{
    if (iface.startsWith("wlan"))
        return "wifi";
    if (iface.startsWith("usb") || iface.startsWith("rndis"))
        return "cable";
    if (iface.startsWith("rmnet"))
        return "mobile";
    return {};
}

// значение из файла вида «КЛЮЧ="значение"» (/etc/os-release)
QString osValue(const QString &text, const QString &key)
{
    for (const QString &line : text.split('\n'))
        if (line.startsWith(key + '='))
            return line.mid(key.size() + 1).remove('"').trimmed();
    return {};
}

// датчики тепла ядра: имя (type) → °C; у ядра — тысячные доли градуса
QHash<QString, double> thermalZones()
{
    QHash<QString, double> zones;
    const QDir dir("/sys/class/thermal");
    for (const QString &z : dir.entryList({"thermal_zone*"}, QDir::Dirs)) {
        bool ok = false;
        const double t = readAll(dir.filePath(z + "/temp")).trimmed().toDouble(&ok);
        if (ok)
            zones.insert(readAll(dir.filePath(z + "/type")).trimmed(), t / 1000.0);
    }
    return zones;
}

// батарея — первый источник питания типа Battery (у Nothing Phone 1 — qcom-battmgr-bat)
QVariantMap battery()
{
    QVariantMap b{{"present", false}};
    const QDir dir("/sys/class/power_supply");
    for (const QString &name : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString at = dir.filePath(name) + '/';
        if (readAll(at + "type").trimmed() != "Battery")
            continue;
        const QString status = readAll(at + "status").trimmed();
        b["present"] = true;
        b["percent"] = readAll(at + "capacity").trimmed().toInt();
        b["status"] = status == "Charging" ? "charging" : status == "Discharging" ? "discharging"
                    : status == "Full" ? "full" : "idle";
        b["currentMa"] = qRound(readAll(at + "current_now").trimmed().toDouble() / 1000.0);   // у ядра — мкА; + заряд, − разряд
        b["volts"] = readAll(at + "voltage_now").trimmed().toDouble() / 1e6;                         // мкВ
        b["tempC"] = readAll(at + "temp").trimmed().toDouble() / 10.0;                               // десятые °C
        b["cycles"] = readAll(at + "cycle_count").trimmed().toInt();
        break;
    }
    return b;
}

} // namespace

// Сети — у служб системы, отдельными процессами: ответ nmcli и mmcli ждать в потоке интерфейса нельзя (десятки мс).
// Wi-Fi: строка подключённой сети «*:имя:сила»; сотовая: «ключ : значение» по модему (-K)
void SystemStats::askNetworks()
{
    if (m_asking)
        return;
    m_asking = true;
    auto *nm = new QProcess(this);
    connect(nm, &QProcess::finished, this, [this, nm] {
        QVariantMap wifi{{"ssid", QString()}, {"signal", 0}};
        for (const QString &line : QString::fromUtf8(nm->readAllStandardOutput()).split('\n'))
            if (line.startsWith("*:")) {
                const int last = line.lastIndexOf(':');
                wifi["ssid"] = line.mid(2, last - 2).replace("\\:", ":");
                wifi["signal"] = line.mid(last + 1).toInt();
            }
        m_wifi = wifi;
        nm->deleteLater();
    });
    connect(nm, &QProcess::errorOccurred, nm, &QObject::deleteLater);
    nm->start("nmcli", {"-t", "-f", "IN-USE,SSID,SIGNAL", "device", "wifi", "list", "--rescan", "no"});

    auto *mm = new QProcess(this);
    connect(mm, &QProcess::finished, this, [this, mm] {
        QHash<QString, QString> kv;
        for (const QString &line : QString::fromUtf8(mm->readAllStandardOutput()).split('\n')) {
            const int colon = line.indexOf(':');
            if (colon > 0)
                kv.insert(line.left(colon).trimmed(), line.mid(colon + 1).trimmed());
        }
        const QString state = kv.value("modem.generic.state");
        const QString failed = kv.value("modem.generic.state-failed-reason");
        QVariantMap cell;
        cell["state"] = kv.isEmpty() ? "unknown"
                      : failed == "sim-missing" ? "nosim"
                      : state == "registered" || state == "connected" || state == "connecting" ? "registered"
                      : state == "searching" || state == "enabled" ? "searching"
                      : state == "disabled" || state == "locked" || state == "failed" ? "off" : "unknown";
        const QString op = kv.value("modem.3gpp.operator-name");
        cell["operator"] = op == "--" ? QString() : op;
        cell["signal"] = kv.value("modem.generic.signal-quality.value").toInt();
        m_cell = cell;
        m_asking = false;
        mm->deleteLater();
    });
    connect(mm, &QProcess::errorOccurred, this, [this, mm] { m_asking = false; mm->deleteLater(); });
    mm->start("mmcli", {"-m", "any", "-K"});
}

void SystemStats::refresh()
{
    if (m_sampling.exchange(true))
        return;
    // экран — у Qt, сети — ответы nmcli и mmcli: берём в потоке интерфейса, остальное читает фоновый поток
    QVariantMap screen;
    // Пиксели — у драйвера экрана: размер QScreen в точках округлён (393 × 873 точки при плотности 2,75 —
    // 1081 × 2401 пиксель)
    if (const QScreen *scr = QGuiApplication::primaryScreen()) {
        const QSize px = scr->handle() ? scr->handle()->geometry().size() : scr->size() * scr->devicePixelRatio();
        screen = QVariantMap{{"width", px.width()}, {"height", px.height()}, {"hz", scr->refreshRate()}};
    }
    askNetworks();   // ответ — к следующему замеру
    std::thread([this, screen, wifi = m_wifi, cell = m_cell] {
        const QVariantMap data = sample(screen, wifi, cell);
        QMetaObject::invokeMethod(this, [this, data] {
            m_sampling = false;
            emit sampled(data);
        }, Qt::QueuedConnection);
    }).detach();
}

QVariantMap SystemStats::sample(const QVariantMap &screen, const QVariantMap &wifi, const QVariantMap &cell)
{
    QVariantMap out;

    // что это за телефон и система — не меняется, читается один раз
    if (m_static.isEmpty()) {
        m_static["model"] = readAll("/sys/firmware/devicetree/base/model").remove(QChar(0)).trimmed();
        m_static["soc"] = (readAll("/sys/devices/soc0/family").trimmed() + ' '
                           + readAll("/sys/devices/soc0/machine").trimmed()).trimmed();
        m_static["os"] = osValue(readAll("/etc/os-release"), "PRETTY_NAME");
        utsname u{};
        m_static["kernel"] = uname(&u) == 0 ? QString::fromLatin1(u.release) : QString();
    }
    out = m_static;

    out["battery"] = battery();
    // тепло: процессор — самое горячее ядро (cpuN-thermal), корпус — датчик под экраном (sdm-skin-thermal)
    double cpuC = -1, skinC = -1;
    const QHash<QString, double> zones = thermalZones();
    for (auto it = zones.cbegin(); it != zones.cend(); ++it) {
        if (QRegularExpression("^cpu\\d+-thermal$").match(it.key()).hasMatch())
            cpuC = qMax(cpuC, it.value());
        else if (it.key() == "sdm-skin-thermal")
            skinC = it.value();
    }
    out["cpuC"] = cpuC;
    out["skinC"] = skinC;

    out["screen"] = screen;
    out["wifi"] = wifi;
    out["cell"] = cell;

    // память: занято = всего − доступно (MemAvailable — то, что ядро отдаст без подкачки)
    quint64 total = 0, avail = 0;
    for (const QString &line : readAll("/proc/meminfo").split('\n')) {
        const QStringList f = line.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        if (f.size() >= 2 && f[0] == "MemTotal:")
            total = f[1].toULongLong() * 1024;
        else if (f.size() >= 2 && f[0] == "MemAvailable:")
            avail = f[1].toULongLong() * 1024;
    }
    out["memTotal"] = double(total);
    out["memUsed"] = double(total > avail ? total - avail : 0);

    // процессор: доля не-простоя (всё, кроме idle и iowait) за время с прошлого замера
    const QStringList cpu = readAll("/proc/stat").section('\n', 0, 0).split(' ', Qt::SkipEmptyParts);
    quint64 all = 0, idle = 0;
    for (int i = 1; i < cpu.size(); ++i) {
        const quint64 v = cpu[i].toULongLong();
        all += v;
        if (i == 4 || i == 5)
            idle += v;
    }
    const quint64 busy = all - idle;
    out["cpuLoad"] = m_cpuAll && all > m_cpuAll ? 100.0 * (busy - m_cpuBusy) / (all - m_cpuAll) : -1.0;
    m_cpuBusy = busy;
    m_cpuAll = all;
    int cores = 0;
    for (const QString &line : readAll("/proc/stat").split('\n'))
        cores += QRegularExpression("^cpu\\d+ ").match(line).hasMatch();
    out["cores"] = cores;

    // частоты: кластер — каталог policyN (у Nothing Phone 1: 0 — четыре малых ядра, 4 — три больших, 7 — главное)
    QVariantList freqs;
    const QDir pol("/sys/devices/system/cpu/cpufreq");
    QStringList names = pol.entryList({"policy*"}, QDir::Dirs);
    std::sort(names.begin(), names.end(), [](const QString &a, const QString &b) { return a.mid(6).toInt() < b.mid(6).toInt(); });
    for (const QString &p : names)
        freqs << readAll(pol.filePath(p + "/scaling_cur_freq")).trimmed().toDouble() / 1e6;
    out["freqs"] = freqs;

    // видеочип: текущая частота (devfreq, устройство …gpu), МГц
    double gpuMhz = 0;
    const QDir devfreq("/sys/class/devfreq");
    for (const QString &d : devfreq.entryList({"*gpu*"}, QDir::Dirs))
        gpuMhz = readAll(devfreq.filePath(d + "/cur_freq")).trimmed().toDouble() / 1e6;
    out["gpuMhz"] = gpuMhz;

    // адреса IPv4 по интерфейсам
    QVariantList nets;
    ifaddrs *list = nullptr;
    if (getifaddrs(&list) == 0) {
        for (ifaddrs *a = list; a; a = a->ifa_next) {
            if (!a->ifa_addr || a->ifa_addr->sa_family != AF_INET)
                continue;
            const QString iface = QString::fromLatin1(a->ifa_name);
            const QString kind = kindOf(iface);
            if (kind.isEmpty())
                continue;
            char buf[INET_ADDRSTRLEN] = {};
            inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in *>(a->ifa_addr)->sin_addr, buf, sizeof buf);
            nets << QVariantMap{{"kind", kind}, {"iface", iface}, {"ip", QString::fromLatin1(buf)}};
        }
        freeifaddrs(list);
    }
    out["nets"] = nets;

    // трафик: байты всех внешних интерфейсов (Wi-Fi, кабель, мобильная) за время с прошлого замера
    quint64 rx = 0, tx = 0;
    for (const QString &line : readAll("/proc/net/dev").split('\n')) {
        const int colon = line.indexOf(':');
        if (colon < 0)
            continue;
        const QString iface = line.left(colon).trimmed();
        if (kindOf(iface).isEmpty() || iface.startsWith("r_"))
            continue;
        const QStringList f = line.mid(colon + 1).split(' ', Qt::SkipEmptyParts);
        if (f.size() >= 9) {
            rx += f[0].toULongLong();
            tx += f[8].toULongLong();
        }
    }
    const qint64 ms = m_since.isValid() ? m_since.restart() : (m_since.start(), 0);
    out["rxRate"] = ms > 0 && rx >= m_rx ? (rx - m_rx) * 1000.0 / ms : -1.0;
    out["txRate"] = ms > 0 && tx >= m_tx ? (tx - m_tx) * 1000.0 / ms : -1.0;
    m_rx = rx;
    m_tx = tx;
    return out;
}
