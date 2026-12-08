#include "watch.h"

#include "dbus_plain.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusError>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QStandardPaths>
#include <QNetworkRequest>

#include <utility>

namespace {

const char BLUEZ[] = "org.bluez";
const char ADAPTER[] = "/org/bluez/hci0";
const char ADAPTER_IFACE[] = "org.bluez.Adapter1";
const char DEVICE_IFACE[] = "org.bluez.Device1";
const char CHAR_IFACE[] = "org.bluez.GattCharacteristic1";
const char PROPS[] = "org.freedesktop.DBus.Properties";
const char OBJECTS[] = "org.freedesktop.DBus.ObjectManager";
const char PATH[] = "/org/naomi/Watch";
const char IFACE[] = "org.naomi.Watch";

constexpr int kFreshS = 10 * 60;      // погода старше — скачать снова (на визите часов)
constexpr int kUsableS = 6 * 3600;    // …а без сети отдавать ещё столько
constexpr int kLogS = 4 * 86400;      // заряд в памяти: 4 дня

QDBusConnection sys() { return QDBusConnection::systemBus(); }
QDBusConnection session() { return QDBusConnection::sessionBus(); }
qint64 nowS() { return QDateTime::currentSecsSinceEpoch(); }
QString key(const Proto::City &c) { return QString::asprintf("%.3f,%.3f", c.lat, c.lon); }

// «PopkaWatch» и модель из блока 'B' (как shownName у приложения для iPhone)
QString shownName(const QString &advertised, const QString &board)
{
    static const QHash<QString, QString> models{{"amoled206", "2.06"}, {"amoled175", "1.75"}, {"amoled175g", "1.75 G"}};
    if (advertised.startsWith("PopkaWatch") && models.contains(board))
        return "PopkaWatch " + models.value(board);
    return advertised.isEmpty() ? QStringLiteral("PopkaWatch") : advertised;
}

QString stateFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/naomi/watch.json";
}

} // namespace

Watch::Watch()
    : m_net(new QNetworkAccessManager(this))
{
    m_props = {{"State", "none"}, {"Address", QString()}, {"Name", QString()}, {"Board", QString()}, {"Round", false},
               {"Firmware", QString()}, {"Percent", -1}, {"Millivolts", 0}, {"Charging", false}, {"Usb", false},
               {"LastSeen", 0LL}, {"Since", 0LL}, {"Plugged", 0LL}, {"Rate", 0.0}, {"Log", QVariantList()},
               {"Nearby", QVariantList()}, {"Note", QString()}, {"Exchange", 0.0}, {"WeatherAt", 0LL}, {"Visits", 0}};
    load();
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, &Watch::wait);
    m_safety.setSingleShot(true);
    connect(&m_safety, &QTimer::timeout, this, [this] {
        qInfo("naomi-watchd: обмен завис — кладу трубку");
        hangUp();
    });
    m_searchStop.setSingleShot(true);
    m_searchStop.setInterval(60000);
    connect(&m_searchStop, &QTimer::timeout, this, &Watch::StopSearch);

    sys().connect(BLUEZ, "/", OBJECTS, "InterfacesAdded", this, SLOT(onAdded(QDBusMessage)));
    sys().connect(BLUEZ, "/", OBJECTS, "InterfacesRemoved", this, SLOT(onRemoved(QDBusMessage)));
    sys().connect(BLUEZ, QString(), PROPS, "PropertiesChanged", this, SLOT(onProps(QDBusMessage)));
    auto *w = new QDBusServiceWatcher(BLUEZ, sys(), QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(w, &QDBusServiceWatcher::serviceOwnerChanged, this, [this](const QString &, const QString &, const QString &owner) {
        m_bluez = !owner.isEmpty();
        m_devs.clear();
        m_chars.clear();
        m_connecting = false;
        m_discovering = false;
        if (m_bluez)
            start();
        else
            updateState();
    });
    if (sys().interface()->isServiceRegistered(BLUEZ)) {
        m_bluez = true;
        QMetaObject::invokeMethod(this, &Watch::start, Qt::QueuedConnection);
    }
}

bool Watch::publish()
{
    if (!session().registerObject(PATH, IFACE, this,
                                  QDBusConnection::ExportAllProperties | QDBusConnection::ExportScriptableSlots)) {
        qCritical("naomi-watchd: не зарегистрировать %s: %s", PATH, qPrintable(session().lastError().message()));
        return false;
    }
    if (!session().registerService("org.naomi.Watch")) {
        qCritical("naomi-watchd: не занять имя org.naomi.Watch: %s", qPrintable(session().lastError().message()));
        return false;
    }
    return true;
}

void Watch::set(const QString &name, const QVariant &value)
{
    if (m_props.value(name) == value)
        return;
    m_props[name] = value;
    m_pending[name] = value;
    if (!m_flushQueued) {
        m_flushQueued = true;
        QMetaObject::invokeMethod(this, &Watch::flush, Qt::QueuedConnection);
    }
}

void Watch::flush()
{
    m_flushQueued = false;
    if (m_pending.isEmpty())
        return;
    QDBusMessage msg = QDBusMessage::createSignal(PATH, PROPS, "PropertiesChanged");
    msg << QString(IFACE) << m_pending << QStringList();
    session().send(msg);
    m_pending.clear();
}

void Watch::call(const QString &path, const QString &iface, const QString &method, const QVariantList &args,
                 std::function<void(const QDBusMessage &)> done, int timeoutMs)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(BLUEZ, path, iface, method);
    msg.setArguments(args);
    auto *w = new QDBusPendingCallWatcher(sys().asyncCall(msg, timeoutMs), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [w, done = std::move(done)](QDBusPendingCallWatcher *) {
        w->deleteLater();
        if (done)
            done(w->reply());
    });
}

// ---- BlueZ ----------------------------------------------------------------------------------------------------

void Watch::start()
{
    call("/", OBJECTS, "GetManagedObjects", {}, [this](const QDBusMessage &r) {
        if (r.type() != QDBusMessage::ReplyMessage)
            return;
        const QVariantMap objects = plain(r.arguments().value(0)).toMap();
        m_devs.clear();
        m_chars.clear();
        for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
            const QVariantMap ifaces = it.value().toMap();
            if (ifaces.contains(DEVICE_IFACE))
                m_devs[it.key()] = ifaces.value(DEVICE_IFACE).toMap();
            if (ifaces.contains(CHAR_IFACE))
                m_chars[it.key()] = ifaces.value(CHAR_IFACE).toMap();
            if (it.key() == ADAPTER)
                m_powered = ifaces.value(ADAPTER_IFACE).toMap().value("Powered").toBool();
        }
        qInfo("naomi-watchd: BlueZ на месте, Bluetooth %s; часы — %s", m_powered ? "включён" : "выключен",
              address().isEmpty() ? "не привязаны" : qPrintable(name() + " " + address()));
        updateState();
        wait();
    });
}

void Watch::onAdded(const QDBusMessage &msg)
{
    const QString path = plain(msg.arguments().value(0)).toString();
    const QVariantMap ifaces = plain(msg.arguments().value(1)).toMap();
    if (ifaces.contains(CHAR_IFACE))
        m_chars[path] = ifaces.value(CHAR_IFACE).toMap();
    if (ifaces.contains(DEVICE_IFACE)) {
        m_devs[path] = ifaces.value(DEVICE_IFACE).toMap();
        if (m_searching)
            publishNearby();
        if (m_finding && path == pathOf(address())) {
            qInfo("naomi-watchd: свои часы снова в эфире");
            m_finding = false;
            discovery(false);
            wait();
        }
    }
}

void Watch::onRemoved(const QDBusMessage &msg)
{
    const QString path = plain(msg.arguments().value(0)).toString();
    const QStringList ifaces = plain(msg.arguments().value(1)).toStringList();
    if (ifaces.contains(CHAR_IFACE))
        m_chars.remove(path);
    if (ifaces.contains(DEVICE_IFACE)) {
        m_devs.remove(path);
        if (m_searching)
            publishNearby();
    }
}

void Watch::onProps(const QDBusMessage &msg)
{
    const QString iface = msg.arguments().value(0).toString();
    const QVariantMap changed = plainMap(msg.arguments().value(1));
    const QString path = msg.path();
    if (iface == ADAPTER_IFACE && path == ADAPTER) {
        if (changed.contains("Powered")) {
            m_powered = changed.value("Powered").toBool();
            if (!m_powered) {
                m_connecting = false;
                m_discovering = false;
                m_searching = false;
            }
            updateState();
            wait();
        }
        return;
    }
    if (iface == CHAR_IFACE) {
        QVariantMap &c = m_chars[path];
        for (auto it = changed.cbegin(); it != changed.cend(); ++it)
            c[it.key()] = it.value();
        // BlueZ помнит подписку и сам ставит её при новом подключении — отчёт может прийти раньше, чем начался обмен
        if (!m_exchanging && changed.contains("Value") && c.value("UUID").toString().compare(Proto::ReportChar, Qt::CaseInsensitive) == 0) {
            const QString dev = path.section('/', 0, 4);
            if (dev == pathOf(address()) || (!m_pairing.isEmpty() && dev == pathOf(m_pairing)))
                beginExchange(dev);
        }
        if (m_exchanging && path == m_reportPath && changed.contains("Value")) {
            QByteArray whole;
            if (m_asm.add(changed.value("Value").toByteArray(), &whole))
                got(whole);
        }
        return;
    }
    if (iface != DEVICE_IFACE)
        return;
    QVariantMap &d = m_devs[path];
    for (auto it = changed.cbegin(); it != changed.cend(); ++it)
        d[it.key()] = it.value();
    for (const QString &k : plain(msg.arguments().value(2)).toStringList())
        d.remove(k);
    if (m_searching && (changed.contains("RSSI") || changed.contains("Name") || changed.contains("UUIDs")))
        publishNearby();
    const bool ours = path == pathOf(address()) || (!m_pairing.isEmpty() && path == pathOf(m_pairing));
    if (!ours)
        return;
    if (changed.contains("Connected") && !changed.value("Connected").toBool()) {
        endExchange();
        return;
    }
    if (d.value("Connected").toBool() && d.value("ServicesResolved").toBool())
        beginExchange(path);
}

QString Watch::pathOf(const QString &address) const
{
    if (address.isEmpty())
        return QString();
    return QString(ADAPTER) + "/dev_" + QString(address).replace(':', '_').toUpper();
}

QString Watch::charPath(const QString &devPath, const char *uuid) const
{
    for (auto it = m_chars.cbegin(); it != m_chars.cend(); ++it)
        if (it.key().startsWith(devPath + "/") && it->value("UUID").toString().compare(uuid, Qt::CaseInsensitive) == 0)
            return it.key();
    return QString();
}

void Watch::discovery(bool on)
{
    if (!m_powered || on == m_discovering)
        return;
    m_discovering = on;
    if (!on) {
        call(ADAPTER, ADAPTER_IFACE, "StopDiscovery", {});
        return;
    }
    // только LE и только сервис часов; DuplicateData — сила сигнала идёт и дальше, пока ищем
    QVariantMap filter{{"UUIDs", QStringList{Proto::Service}}, {"Transport", "le"}, {"DuplicateData", true}};
    call(ADAPTER, ADAPTER_IFACE, "SetDiscoveryFilter", {filter}, [this](const QDBusMessage &) {
        call(ADAPTER, ADAPTER_IFACE, "StartDiscovery", {}, [this](const QDBusMessage &r) {
            if (r.type() == QDBusMessage::ErrorMessage && !r.errorName().endsWith("InProgress")) {
                qWarning("naomi-watchd: поиск не начался: %s", qPrintable(r.errorMessage()));
                m_discovering = false;
            }
        });
    });
}

// ---- состояние --------------------------------------------------------------------------------------------------

void Watch::updateState()
{
    QString s;
    if (!m_bluez || !m_powered)
        s = "off";
    else if (m_exchanging && m_pairing.isEmpty())
        s = "exchanging";
    else if (!m_pairing.isEmpty())
        s = "pairing";
    else if (m_searching)
        s = "searching";
    else if (!address().isEmpty())
        s = "waiting";
    else
        s = "none";
    set("State", s);
}

// Свои часы: подключение, которое ждёт, сколько надо (Connect у BlueZ ждёт объявления часов ~20 с, потом — снова)
void Watch::wait()
{
    updateState();
    if (!m_bluez || !m_powered || address().isEmpty() || m_connecting || m_exchanging || m_searching || !m_pairing.isEmpty())
        return;
    const QString path = pathOf(address());
    if (!m_devs.contains(path)) {   // BlueZ забыл часы (не было связи) — найти их в эфире
        if (!m_finding)
            qInfo("naomi-watchd: часов нет в списке BlueZ — слушаю эфир, пока не объявятся");
        m_finding = true;
        discovery(true);
        return;
    }
    const QVariantMap d = m_devs.value(path);
    if (d.value("Connected").toBool()) {
        if (d.value("ServicesResolved").toBool())
            beginExchange(path);
        return;
    }
    connectTo(path);
}

void Watch::connectTo(const QString &path)
{
    m_connecting = true;
    call(path, DEVICE_IFACE, "Connect", {}, [this, path](const QDBusMessage &r) {
        m_connecting = false;
        if (r.type() == QDBusMessage::ErrorMessage) {
            const bool pairing = !m_pairing.isEmpty() && path == pathOf(m_pairing);
            if (pairing) {   // (поиск нашёл часы, но связь не вышла: их окно кончилось)
                qInfo("naomi-watchd: привязка не вышла: %s", qPrintable(r.errorMessage()));
                m_pairing.clear();
                set("Note", "failed");
                updateState();
                return;
            }
            // часы не объявлялись (ядро не дождалось) — снова; «нет такого» — BlueZ забыл часы, искать в эфире
            m_retry.start(r.errorName().endsWith("UnknownObject") || r.errorName().endsWith("DoesNotExist") ? 100 : 1000);
            return;
        }
        const QVariantMap d = m_devs.value(path);
        if (d.value("Connected").toBool() && d.value("ServicesResolved").toBool())
            beginExchange(path);
    }, 60000);
}

// ---- обмен ------------------------------------------------------------------------------------------------------

void Watch::beginExchange(const QString &path)
{
    if (m_exchanging)
        return;
    m_exchanging = true;
    m_gotReport = false;
    m_devPath = path;
    m_startedMs = QDateTime::currentMSecsSinceEpoch();
    m_asm.reset();
    m_outbox.clear();
    m_writing = false;
    m_safety.start(25000);   // (часы кладут трубку сами; это — если нет)
    m_reportPath = charPath(path, Proto::ReportChar);
    m_answerPath = charPath(path, Proto::AnswerChar);
    updateState();
    subscribe(0);
}

// подписка на отчёт — знак часам: «телефон готов» (характеристики BlueZ показывает чуть позже ServicesResolved — ждём)
void Watch::subscribe(int tries)
{
    if (!m_exchanging)
        return;
    m_reportPath = charPath(m_devPath, Proto::ReportChar);
    m_answerPath = charPath(m_devPath, Proto::AnswerChar);
    if (m_reportPath.isEmpty() || m_answerPath.isEmpty()) {
        if (tries < 20) {
            QTimer::singleShot(100, this, [this, tries] { subscribe(tries + 1); });
            return;
        }
        qWarning("naomi-watchd: у часов нет сервиса PopkaWatch — кладу трубку");
        hangUp();
        return;
    }
    call(m_reportPath, CHAR_IFACE, "StartNotify", {}, [this](const QDBusMessage &r) {
        if (r.type() == QDBusMessage::ErrorMessage && !r.errorName().endsWith("InProgress"))
            qWarning("naomi-watchd: подписка не вышла: %s", qPrintable(r.errorMessage()));
    });
}

void Watch::got(const QByteArray &bytes)
{
    const Proto::Report r = Proto::parse(bytes);
    if (!r.ok) {
        qWarning("naomi-watchd: отчёт не разобран (%lld байт)", qlonglong(bytes.size()));
        return;
    }
    qInfo("naomi-watchd: отчёт %lld байт через %lld мс", qlonglong(bytes.size()), QDateTime::currentMSecsSinceEpoch() - m_startedMs);
    m_safety.start(25000);
    const bool pairing = !m_pairing.isEmpty();
    const bool mine = !pairing && m_devPath == pathOf(address());
    if (r.linkState == 3) {   // Unpair на часах: прощание — забыть и здесь
        qInfo("naomi-watchd: часы попрощались (Unpair на часах)");
        hangUp();
        if (pairing) {
            m_pairing.clear();
            set("Note", "unpaired");
            updateState();
        } else if (mine) {
            forget("unpaired");
        }
        return;
    }
    if (r.linkState == 1 && r.linkPhone != 0 && r.linkPhone != m_phoneId) {   // привязаны к другому телефону
        qInfo("naomi-watchd: часы привязаны к другому телефону — на часах Phone → Unpair, потом Pair");
        hangUp();
        if (mine) {
            forget("others");
        } else {
            m_pairing.clear();
            set("Note", "others");
            updateState();
        }
        return;
    }
    if (pairing) {
        const QString adv = m_devs.value(m_devPath).value("Name").toString();
        set("Address", m_pairing);
        set("Name", shownName(adv, r.board));
        m_pairing.clear();
        set("Note", QString());
        // Trusted — BlueZ помнит часы и после того, как связь кончилась (иначе стирает через 30 с)
        call(m_devPath, PROPS, "Set", {QString(DEVICE_IFACE), QString("Trusted"), QVariant::fromValue(QDBusVariant(true))});
        qInfo("naomi-watchd: привязались к %s (%s)", qPrintable(name()), qPrintable(address()));
    }
    applyReport(r);
    m_gotReport = true;
    updateState();
    if (weatherFresh(r.cities) || r.cities.isEmpty()) {
        send(answerFor(r));
        return;
    }
    // погода старая — сначала «качаю, жди второй ответ» (часы ждут его до 15 с), потом погода
    send(Proto::answer(Proto::Fetching, nowS(), 0, {}, {}, r.fahrenheit, m_phoneId));
    const QString dev = m_devPath;
    fetchWeather(r.cities, [this, r, dev] {
        if (m_exchanging && m_devPath == dev)
            send(answerFor(r));
    });
}

QByteArray Watch::answerFor(const Proto::Report &r)
{
    QList<Proto::City> cities;
    QList<Proto::Weather> weather;
    qint64 oldest = 0;
    for (const Proto::City &c : r.cities) {
        const auto it = m_weather.constFind(key(c));
        if (it == m_weather.cend() || nowS() - it->fetched >= kUsableS)
            continue;
        cities << c;
        weather << *it;
        oldest = oldest == 0 ? it->fetched : qMin(oldest, it->fetched);
    }
    if (cities.isEmpty())
        return Proto::answer(Proto::NoWeather, nowS(), 0, {}, {}, r.fahrenheit, m_phoneId);
    set("WeatherAt", nowS());
    return Proto::answer(Proto::Ok, nowS(), oldest, cities, weather, r.fahrenheit, m_phoneId);
}

void Watch::send(const QByteArray &data)
{
    const int mtu = m_chars.value(m_answerPath).value("MTU", 23).toInt();
    m_outbox += Proto::split(data, qMax(23, mtu) - 3);
    if (!m_writing)
        writeNext();
}

// куски — по одному, каждый с подтверждением (как у iPhone)
void Watch::writeNext()
{
    if (!m_exchanging || m_outbox.isEmpty()) {
        m_writing = false;
        return;
    }
    m_writing = true;
    const QByteArray piece = m_outbox.takeFirst();
    call(m_answerPath, CHAR_IFACE, "WriteValue", {piece, QVariantMap{{"type", "request"}}}, [this](const QDBusMessage &r) {
        if (r.type() == QDBusMessage::ErrorMessage) {
            if (m_exchanging)   // (после последнего куска часы кладут трубку, не дождавшись подтверждения, — это не ошибка)
                qWarning("naomi-watchd: ответ не записан: %s", qPrintable(r.errorMessage()));
            m_outbox.clear();
        }
        writeNext();
    });
}

void Watch::endExchange()
{
    m_safety.stop();
    if (m_exchanging) {
        const double secs = (QDateTime::currentMSecsSinceEpoch() - m_startedMs) / 1000.0;
        if (m_gotReport) {
            set("Exchange", secs);
            set("Visits", visits() + 1);
            qInfo("naomi-watchd: визит %.1f с, заряд %d %%", secs, percent());
        }
        if (!m_pairing.isEmpty() && !m_gotReport) {   // положили трубку, не сказав, чьи
            m_pairing.clear();
            set("Note", "failed");
        }
    }
    // подписку снять: иначе BlueZ поставит её сам при следующем подключении, раньше, чем начнётся обмен
    if (!m_reportPath.isEmpty())
        call(m_reportPath, CHAR_IFACE, "StopNotify", {});
    m_exchanging = false;
    m_gotReport = false;
    m_devPath.clear();
    m_reportPath.clear();
    m_answerPath.clear();
    m_outbox.clear();
    m_writing = false;
    updateState();
    m_retry.start(300);
}

void Watch::hangUp()
{
    if (!m_devPath.isEmpty())
        call(m_devPath, DEVICE_IFACE, "Disconnect", {});
}

// ---- отчёт: заряд и расход (как AppModel.battery у iPhone) --------------------------------------------------------

void Watch::applyReport(const Proto::Report &r)
{
    const qint64 now = nowS();
    set("Percent", r.percent);
    set("Millivolts", r.millivolts);
    set("Charging", r.charging);
    set("Usb", r.usb);
    set("LastSeen", now);
    if (!r.firmware.isEmpty())
        set("Firmware", r.firmware);
    if (r.round >= 0) {
        // (1.75 G со стороной «прямоугольник в круге» шлёт 0 — стекло у неё всё равно круглое)
        set("Round", r.round == 1 || r.board.startsWith("amoled175"));
        set("Board", r.board);
        set("Name", shownName(name(), r.board));
    }
    set("Since", r.unplugged);
    set("Plugged", r.plugged);

    QVariantList log;   // 4 дня; визиты в пределах 2 минут — одна точка
    for (const QVariant &v : this->log())
        if (now - v.toMap().value("t").toLongLong() < kLogS)
            log << v;
    if (r.percent >= 0) {
        if (!log.isEmpty() && now - log.last().toMap().value("t").toLongLong() < 120)
            log.removeLast();
        log << QVariantMap{{"t", now}, {"p", r.percent}, {"c", r.charging}};
    }
    set("Log", log);

    double rate = 0;
    const qint64 u = r.unplugged, e = r.plugged;
    if (u > 0 && e == 0 && !r.usb) {   // на батарее: от снятия с кабеля
        const double hours = (now - u) / 3600.0, drop = r.unpluggedPercent - r.percent;
        if (r.unpluggedPercent >= 0 && r.percent >= 0 && hours >= 0.5 && drop >= 1)
            rate = drop / hours;
    } else if (u > 0 && e > u) {   // на кабеле: прошлый забег — по точкам
        QList<QVariantMap> pts;
        for (const QVariant &v : log) {
            const QVariantMap m = v.toMap();
            const qint64 t = m.value("t").toLongLong();
            if (t >= u && t <= e + 60 && !m.value("c").toBool())
                pts << m;
        }
        if (pts.size() >= 2 && pts.last().value("t").toLongLong() - pts.first().value("t").toLongLong() >= 1800
            && pts.first().value("p").toInt() > pts.last().value("p").toInt())
            rate = (pts.first().value("p").toInt() - pts.last().value("p").toInt())
                 / ((pts.last().value("t").toLongLong() - pts.first().value("t").toLongLong()) / 3600.0);
        else if (r.unpluggedPercent >= 0 && !pts.isEmpty() && pts.last().value("p").toInt() < r.unpluggedPercent)
            rate = (r.unpluggedPercent - pts.last().value("p").toInt()) / ((pts.last().value("t").toLongLong() - u) / 3600.0);
    }
    set("Rate", rate);
    save();
}

// ---- погода -----------------------------------------------------------------------------------------------------

bool Watch::weatherFresh(const QList<Proto::City> &cities) const
{
    for (const Proto::City &c : cities) {
        const auto it = m_weather.constFind(key(c));
        if (it == m_weather.cend() || nowS() - it->fetched >= kFreshS)
            return false;
    }
    return true;
}

void Watch::fetchWeather(const QList<Proto::City> &cities, std::function<void()> done)
{
    m_afterFetch << std::move(done);
    if (m_fetching)
        return;
    m_fetching = true;
    QNetworkRequest req(Proto::forecastUrl(cities));
    req.setTransferTimeout(8000);
    QNetworkReply *reply = m_net->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, cities] {
        reply->deleteLater();
        bool ok = false;
        const QList<Proto::Weather> got =
            reply->error() == QNetworkReply::NoError ? Proto::parseForecast(reply->readAll(), nowS(), &ok) : QList<Proto::Weather>{};
        if (ok && got.size() == cities.size()) {
            for (int k = 0; k < cities.size(); ++k)
                m_weather[key(cities[k])] = got[k];
        } else {
            qWarning("naomi-watchd: погода не скачалась: %s", qPrintable(reply->errorString()));
        }
        m_fetching = false;
        const auto after = std::exchange(m_afterFetch, {});
        for (const auto &f : after)
            f();
    });
}

// ---- поиск и привязка ------------------------------------------------------------------------------------------

void Watch::publishNearby()
{
    QVariantList list;
    for (auto it = m_devs.cbegin(); it != m_devs.cend(); ++it) {
        const QVariantMap &d = it.value();
        const bool watch = d.value("UUIDs").toStringList().contains(Proto::Service, Qt::CaseInsensitive)
                        || d.value("Name").toString().startsWith("PopkaWatch");
        if (!watch || !d.contains("RSSI"))
            continue;
        list << QVariantMap{{"address", d.value("Address")}, {"name", d.value("Name", "PopkaWatch")},
                            {"rssi", d.value("RSSI").toInt()}};
    }
    set("Nearby", list);
}

void Watch::Search()
{
    if (!m_powered)
        return;
    m_searching = true;
    m_searchStop.start();
    set("Note", QString());
    if (m_connecting && !address().isEmpty())   // (ожидание своих часов мешает поиску — снять на время)
        call(pathOf(address()), DEVICE_IFACE, "Disconnect", {});
    m_finding = false;
    discovery(true);
    publishNearby();
    updateState();
}

void Watch::StopSearch()
{
    m_searchStop.stop();
    if (!m_searching)
        return;
    m_searching = false;
    if (!m_finding)
        discovery(false);
    set("Nearby", QVariantList());
    updateState();
    m_retry.start(300);
}

void Watch::Pair(const QString &address)
{
    if (!m_powered || address.isEmpty())
        return;
    const QString path = pathOf(address);
    if (!m_devs.contains(path))
        return;
    m_searchStop.stop();
    m_searching = false;
    discovery(false);
    set("Nearby", QVariantList());
    if (!this->address().isEmpty() && this->address() != address)
        forget(QString());
    m_pairing = address;
    set("Note", QString());
    updateState();
    qInfo("naomi-watchd: привязываюсь к %s", qPrintable(address));
    const QVariantMap d = m_devs.value(path);
    if (d.value("Connected").toBool() && d.value("ServicesResolved").toBool())
        beginExchange(path);
    else
        connectTo(path);
}

void Watch::Forget()
{
    forget(QString());
}

void Watch::forget(const QString &note)
{
    const QString addr = address();
    qInfo("naomi-watchd: часы забыты%s", note.isEmpty() ? "" : qPrintable(" (" + note + ")"));
    m_retry.stop();
    m_finding = false;
    discovery(false);
    set("Address", QString());
    for (const char *k : {"Name", "Board", "Firmware"})
        set(k, QString());
    set("Round", false);
    set("Percent", -1);
    set("Millivolts", 0);
    set("Charging", false);
    set("Usb", false);
    set("LastSeen", 0LL);
    set("Since", 0LL);
    set("Plugged", 0LL);
    set("Rate", 0.0);
    set("Log", QVariantList());
    set("Exchange", 0.0);
    set("WeatherAt", 0LL);
    set("Note", note);
    save();
    if (!addr.isEmpty() && m_devs.contains(pathOf(addr)))   // (и ожидание подключения снимается)
        call(ADAPTER, ADAPTER_IFACE, "RemoveDevice", {QVariant::fromValue(QDBusObjectPath(pathOf(addr)))});
    updateState();
}

// ---- память ------------------------------------------------------------------------------------------------------

void Watch::load()
{
    QFile f(stateFile());
    QJsonObject o;
    if (f.open(QIODevice::ReadOnly))
        o = QJsonDocument::fromJson(f.readAll()).object();
    m_phoneId = quint32(o.value("phoneId").toDouble());
    if (m_phoneId == 0) {   // номер этого телефона для часов: случайный, один раз (0 у часов — «любой»)
        while (m_phoneId == 0)
            m_phoneId = QRandomGenerator::system()->generate();
    }
    for (const char *k : {"Address", "Name", "Board", "Firmware"})
        m_props[k] = o.value(k).toString();
    m_props["Round"] = o.value("Round").toBool();
    m_props["Percent"] = o.value("Percent").toInt(-1);
    m_props["Millivolts"] = o.value("Millivolts").toInt();
    m_props["Charging"] = o.value("Charging").toBool();
    m_props["Usb"] = o.value("Usb").toBool();
    for (const char *k : {"LastSeen", "Since", "Plugged", "WeatherAt"})
        m_props[k] = qlonglong(o.value(k).toDouble());
    m_props["Rate"] = o.value("Rate").toDouble();
    m_props["Exchange"] = o.value("Exchange").toDouble();
    QVariantList log;
    for (const QJsonValue &v : o.value("Log").toArray()) {
        const QJsonObject m = v.toObject();
        log << QVariantMap{{"t", qlonglong(m.value("t").toDouble())}, {"p", m.value("p").toInt()}, {"c", m.value("c").toBool()}};
    }
    m_props["Log"] = log;
    save();   // (номер телефона — сразу на диск)
}

void Watch::save()
{
    QJsonObject o;
    o["phoneId"] = double(m_phoneId);
    for (const char *k : {"Address", "Name", "Board", "Firmware"})
        o[k] = m_props.value(k).toString();
    o["Round"] = m_props.value("Round").toBool();
    for (const char *k : {"Percent", "Millivolts"})
        o[k] = m_props.value(k).toInt();
    for (const char *k : {"Charging", "Usb"})
        o[k] = m_props.value(k).toBool();
    for (const char *k : {"LastSeen", "Since", "Plugged", "WeatherAt"})
        o[k] = double(m_props.value(k).toLongLong());
    o["Rate"] = m_props.value("Rate").toDouble();
    o["Exchange"] = m_props.value("Exchange").toDouble();
    QJsonArray log;
    for (const QVariant &v : m_props.value("Log").toList()) {
        const QVariantMap m = v.toMap();
        log.append(QJsonObject{{"t", double(m.value("t").toLongLong())}, {"p", m.value("p").toInt()}, {"c", m.value("c").toBool()}});
    }
    o["Log"] = log;
    QDir().mkpath(QFileInfo(stateFile()).path());
    QSaveFile f(stateFile());
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
        f.commit();
    }
}
