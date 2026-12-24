#include "cable.h"

#include <QDir>
#include <QFile>
#include <QLoggingCategory>
#include <QProcess>
#include <QSettings>
#include <QSocketNotifier>

#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <sys/socket.h>
#include <unistd.h>

Q_LOGGING_CATEGORY(lcCable, "naomid.cable")

namespace {

const char IFACE[] = "usb0";            // сеть по кабелю (гаджет ncm.usb0 postmarketOS)
const char SELF[] = "172.16.42.1";      // адрес телефона на кабеле (postmarketOS, unudhcpd)
const char PEER[] = "172.16.42.2";      // тот, кто на кабеле: единственный адрес, который раздаёт unudhcpd
const char NET[] = "172.16.0.0/16";
const char TABLE[] = "77";              // маршруты для пакетов с адреса кабеля: проверка идёт через кабель и до маршрута
const char RULE[] = "1078";
const char METRIC[] = "100";            // главнее Wi-Fi: NetworkManager ставит ему 600
const char *const PROBE[] = {"1.1.1.1", "8.8.8.8"};   // интернет есть — хоть один ответил
const int EARLY[] = {1500, 4000, 10000};              // после подключения Малинка ещё получает адрес — проверки чаще
const int EVERY = 60000;
const char STORE[] = "/var/lib/naomi/state/cable.conf";

QByteArray readFile(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll().trimmed() : QByteArray();
}

// маршрут в интернет через кабель: строка usb0 с нулевыми назначением и маской в /proc/net/route (главная таблица)
bool defaultViaCable()
{
    const QList<QByteArray> lines = readFile("/proc/net/route").split('\n');
    for (const QByteArray &line : lines) {
        const QList<QByteArray> f = line.simplified().split(' ');
        if (f.size() >= 8 && f[0] == IFACE && f[1] == "00000000" && f[7] == "00000000")
            return true;
    }
    return false;
}

// короткие команды настройки сети, по очереди; ошибки отдельных строк не важны (убрать то, чего нет)
void sh(const QString &script)
{
    QProcess p;
    p.setProcessChannelMode(QProcess::ForwardedErrorChannel);
    p.start("/bin/sh", {"-c", script});
    p.waitForFinished(3000);
}

} // namespace

Cable::Cable(QObject *parent)
    : BusObject("/org/naomi/Phone/Cable", "org.naomi.Phone.Cable", parent)
{
    set("Dock", false);
    set("Enabled", QSettings(QLatin1String(STORE), QSettings::IniFormat).value("enabled", true).toBool());
    set("Active", false);
    set("State", "unplugged");

    m_settle.setSingleShot(true);
    m_settle.setInterval(100);
    connect(&m_settle, &QTimer::timeout, this, &Cable::update);
    m_again.setSingleShot(true);
    connect(&m_again, &QTimer::timeout, this, &Cable::check);

    m_netlink = socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC | SOCK_NONBLOCK, NETLINK_ROUTE);
    sockaddr_nl addr = {};
    addr.nl_family = AF_NETLINK;
    addr.nl_groups = RTMGRP_LINK | RTMGRP_IPV4_ROUTE;
    if (m_netlink < 0 || bind(m_netlink, reinterpret_cast<sockaddr *>(&addr), sizeof addr) < 0) {
        qCWarning(lcCable, "netlink не открыть — интернет по кабелю не ведётся");
        if (m_netlink >= 0)
            close(m_netlink);
        m_netlink = -1;
    } else {
        m_notifier = new QSocketNotifier(m_netlink, QSocketNotifier::Read, this);
        connect(m_notifier, &QSocketNotifier::activated, this, [this] {
            char buf[8192];
            while (recv(m_netlink, buf, sizeof buf, 0) > 0) {
            }
            m_settle.start();
        });
    }
    routeDown();   // от прошлого запуска службы мог остаться маршрут — начать с чистого
    update();
}

Cable::~Cable()
{
    // служба остановлена — следить за интернетом Малинки некому: маршрут убрать, интернет по Wi-Fi
    routeDown();
    if (m_netlink >= 0)
        close(m_netlink);
}

void Cable::update()
{
    const bool carrier = m_netlink >= 0 && readFile(QStringLiteral("/sys/class/net/%1/carrier").arg(IFACE)) == "1";
    if (carrier != m_carrier) {
        m_carrier = carrier;
        m_checked = m_ok = false;
        m_early = 0;
        if (carrier) {
            qCInfo(lcCable, "кабель с сетью подключён");
            if (enabled())
                m_again.start(EARLY[0]);
        } else {
            qCInfo(lcCable, "кабель отключён — интернет по Wi-Fi");
            m_again.stop();
            routeDown();
        }
    }
    publish();
}

void Cable::publish()
{
    const bool active = m_carrier && defaultViaCable();
    if (active != this->active())
        qCInfo(lcCable, "интернет — %s", active ? "по кабелю" : "не по кабелю");
    set("Dock", m_carrier);
    set("Active", active);
    set("State", !enabled() ? "off" : !m_carrier ? "unplugged" : active ? "cable" : m_checked ? "none" : "checking");
}

void Cable::check()
{
    if (!m_carrier || !enabled() || m_ping)
        return;
    // пакеты с адреса кабеля — через кабель (таблица 77): проверка не зависит от того, куда сейчас идёт интернет.
    // Кабель вынут (нет несущей) — маршруты через него ядро не считает: интернет сразу по Wi-Fi, без ожидания службы
    sh(QStringLiteral("echo 1 > /proc/sys/net/ipv4/conf/%1/ignore_routes_with_linkdown;"
                      "ip route replace %2 dev %1 table %3 proto static;"
                      "ip route replace default via %4 dev %1 table %3 proto static;"
                      "ip rule show pref %5 | grep -q . || ip rule add pref %5 from %6 lookup %3")
           .arg(IFACE, NET, TABLE, PEER, RULE, SELF));
    probe(0);
}

void Cable::probe(int n)
{
    m_ping = new QProcess(this);
    m_ping->setStandardOutputFile(QProcess::nullDevice());
    m_ping->setStandardErrorFile(QProcess::nullDevice());
    connect(m_ping, &QProcess::finished, this, [this, n](int code, QProcess::ExitStatus status) {
        m_ping->deleteLater();
        m_ping = nullptr;
        const bool ok = status == QProcess::NormalExit && code == 0;
        if (!ok && n + 1 < int(std::size(PROBE)) && m_carrier && enabled()) {
            probe(n + 1);
            return;
        }
        if (!m_carrier || !enabled())
            return;
        if (ok != m_ok || !m_checked)
            qCInfo(lcCable, "через кабель интернет %s", ok ? "есть" : "не найден — остаётся Wi-Fi");
        m_checked = true;
        m_ok = ok;
        if (ok)
            routeUp();
        else
            routeDown();
        publish();
        const int early = int(std::size(EARLY));
        m_again.start(!ok && m_early + 1 < early ? EARLY[++m_early] : EVERY);
    });
    connect(m_ping, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart || !m_ping)
            return;
        qCWarning(lcCable, "ping не запустить — интернет по кабелю не проверить");
        m_ping->deleteLater();
        m_ping = nullptr;
    });
    // два пакета: один потерянный не роняет маршрут
    m_ping->start("ping", {"-q", "-n", "-c", "2", "-W", "2", "-I", SELF, PROBE[n]});
}

void Cable::routeUp()
{
    // DNS — у того, кто на кабеле (Малинка отвечает как её роутер), наравне с Wi-Fi: systemd-resolved спрашивает
    // оба пути и берёт первый ответ; Wi-Fi выключен — отвечает кабель
    sh(QStringLiteral("ip route replace default via %1 dev %2 metric %3 proto static;"
                      "resolvectl dns %2 %1; resolvectl default-route %2 yes")
           .arg(PEER, IFACE, METRIC));
}

void Cable::routeDown()
{
    sh(QStringLiteral("ip route del default dev %1 metric %2 2>/dev/null;"
                      "resolvectl revert %1 2>/dev/null; true")
           .arg(IFACE, METRIC));
}

void Cable::SetEnabled(bool on)
{
    if (on == enabled())
        return;
    QDir().mkpath(QStringLiteral("/var/lib/naomi/state"));
    QSettings(QLatin1String(STORE), QSettings::IniFormat).setValue("enabled", on);
    set("Enabled", on);
    qCInfo(lcCable, "интернет по кабелю %s", on ? "разрешён" : "выключен — по Wi-Fi");
    m_checked = m_ok = false;
    m_early = 0;
    if (on) {
        if (m_carrier)
            m_again.start(0);
    } else {
        m_again.stop();
        routeDown();
        sh(QStringLiteral("ip rule del pref %1 2>/dev/null; ip route flush table %2 2>/dev/null; true").arg(RULE, TABLE));
    }
    publish();
}
