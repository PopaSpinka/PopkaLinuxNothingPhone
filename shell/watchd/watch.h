// naomi-watchd — связь с часами PopkaWatch (docs/WATCH.md): то же, что приложение PopkaWatch для iPhone, только служба.
// Служба пользователя (naomi-watch.service), не naomid: ей не нужен root, и служба заряда батареи от неё не зависит.
//
// Часы держат Bluetooth выключенным и включают его на «визит»: 5 с объявляют свой сервис (при пробуждении, раз в 15 мин
// на руке, раз в час, когда лежат, по событиям). Телефон всё время ждёт их: Device1.Connect у BlueZ — это подключение
// «как только объявятся» (ядро тихо слушает эфир); не дождался — Connect снова. Подключились — подписка на отчёт,
// отчёт, ответ (время и погода городов часов из Open-Meteo), часы кладут трубку сами.
//
// Привязка (Pair, Unpair на часах): часы берут ответ только своего телефона — по номеру в ответе (блок 'P'). Этот номер
// у службы свой (случайный, хранится); у iPhone — свой. Поэтому часы — у одного телефона за раз: перейти на другой —
// на часах Phone → Unpair, затем Pair, и на телефоне «Найти часы».
//
// Для оболочки — объект /org/naomi/Watch на шине пользователя (org.naomi.Watch): свойства ниже, методы Search,
// StopSearch, Pair, Forget. В QML — naomiPhone.watch (phone_client.cpp).
#pragma once

#include "proto.h"

#include <QDBusMessage>
#include <QHash>
#include <QObject>
#include <QTimer>
#include <QVariantMap>

#include <functional>

class QNetworkAccessManager;

class Watch : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.naomi.Watch")
    // off — Bluetooth выключен; none — часов нет; searching — ищем часы рядом; pairing — привязываемся;
    // waiting — ждём визита своих часов; exchanging — обмен идёт
    Q_PROPERTY(QString State READ state)
    Q_PROPERTY(QString Address READ address)        // свои часы ("" — нет)
    Q_PROPERTY(QString Name READ name)              // «PopkaWatch 1.75 G»
    Q_PROPERTY(QString Board READ board)            // id платы из отчёта (amoled175g)
    Q_PROPERTY(bool Round READ round)               // круглые
    Q_PROPERTY(QString Firmware READ firmware)
    Q_PROPERTY(int Percent READ percent)            // −1 — не знаем
    Q_PROPERTY(int Millivolts READ millivolts)
    Q_PROPERTY(bool Charging READ charging)
    Q_PROPERTY(bool Usb READ usb)
    Q_PROPERTY(qlonglong LastSeen READ lastSeen)    // последний отчёт, UTC с (0 — не было)
    Q_PROPERTY(qlonglong Since READ since)          // на батарее с (снят с кабеля), UTC с; 0 — нет данных
    Q_PROPERTY(qlonglong Plugged READ plugged)      // подключён снова (0 — ещё на батарее)
    Q_PROPERTY(double Rate READ rate)               // расход, %/ч (0 — ещё не знаем)
    Q_PROPERTY(QVariantList Log READ log)           // заряд за 4 дня: {t (UTC с), p (%), c (заряжались)}
    Q_PROPERTY(QVariantList Nearby READ nearby)     // найденные часы: {address, name, rssi}
    Q_PROPERTY(QString Note READ note)              // почему часы не наши: unpaired, others, failed ("" — всё хорошо)
    Q_PROPERTY(double Exchange READ exchange)       // длина последнего обмена, с
    Q_PROPERTY(qlonglong WeatherAt READ weatherAt)  // когда погода ушла на часы, UTC с
    Q_PROPERTY(int Visits READ visits)              // визитов с запуска службы

public:
    Watch();
    bool publish();

    QString state() const { return p("State").toString(); }
    QString address() const { return p("Address").toString(); }
    QString name() const { return p("Name").toString(); }
    QString board() const { return p("Board").toString(); }
    bool round() const { return p("Round").toBool(); }
    QString firmware() const { return p("Firmware").toString(); }
    int percent() const { return p("Percent").toInt(); }
    int millivolts() const { return p("Millivolts").toInt(); }
    bool charging() const { return p("Charging").toBool(); }
    bool usb() const { return p("Usb").toBool(); }
    qlonglong lastSeen() const { return p("LastSeen").toLongLong(); }
    qlonglong since() const { return p("Since").toLongLong(); }
    qlonglong plugged() const { return p("Plugged").toLongLong(); }
    double rate() const { return p("Rate").toDouble(); }
    QVariantList log() const { return p("Log").toList(); }
    QVariantList nearby() const { return p("Nearby").toList(); }
    QString note() const { return p("Note").toString(); }
    double exchange() const { return p("Exchange").toDouble(); }
    qlonglong weatherAt() const { return p("WeatherAt").toLongLong(); }
    int visits() const { return p("Visits").toInt(); }

public slots:
    Q_SCRIPTABLE void Search();                       // искать часы рядом 60 с (часы надо разбудить тапом)
    Q_SCRIPTABLE void StopSearch();
    Q_SCRIPTABLE void Pair(const QString &address);   // привязаться к найденным
    Q_SCRIPTABLE void Forget();                       // забыть свои часы

private slots:
    void onProps(const QDBusMessage &msg);
    void onAdded(const QDBusMessage &msg);
    void onRemoved(const QDBusMessage &msg);

private:
    QVariant p(const QString &name) const { return m_props.value(name); }
    void set(const QString &name, const QVariant &value);
    void flush();
    void call(const QString &path, const QString &iface, const QString &method, const QVariantList &args,
              std::function<void(const QDBusMessage &)> done = {}, int timeoutMs = -1);

    void start();                 // BlueZ появился
    void updateState();
    void wait();                  // ждать визита своих часов
    void connectTo(const QString &path);
    void beginExchange(const QString &path);
    void subscribe(int tries);
    void got(const QByteArray &bytes);
    void send(const QByteArray &data);
    void writeNext();
    void endExchange();
    void hangUp();
    void forget(const QString &note);
    void fetchWeather(const QList<Proto::City> &cities, std::function<void()> done);
    QByteArray answerFor(const Proto::Report &r);
    bool weatherFresh(const QList<Proto::City> &cities) const;
    void applyReport(const Proto::Report &r);
    void publishNearby();
    void discovery(bool on);
    QString pathOf(const QString &address) const;
    QString charPath(const QString &devPath, const char *uuid) const;
    void load();
    void save();

    QVariantMap m_props, m_pending;
    bool m_flushQueued = false;

    bool m_powered = false;
    bool m_bluez = false;
    QHash<QString, QVariantMap> m_devs;    // путь → свойства org.bluez.Device1
    QHash<QString, QVariantMap> m_chars;   // путь → свойства org.bluez.GattCharacteristic1

    quint32 m_phoneId = 0;
    QString m_pairing;            // адрес часов, к которым привязываемся
    bool m_searching = false;
    bool m_finding = false;       // свои часы пропали из BlueZ — ищем их в эфире
    bool m_discovering = false;
    bool m_connecting = false;    // Device1.Connect ждёт ответа
    bool m_exchanging = false;
    bool m_gotReport = false;
    QString m_devPath, m_reportPath, m_answerPath;
    qint64 m_startedMs = 0;
    Proto::Assembler m_asm;
    QList<QByteArray> m_outbox;
    bool m_writing = false;
    QTimer m_retry;               // Connect снова
    QTimer m_safety;              // обмен завис — положить трубку
    QTimer m_searchStop;

    QNetworkAccessManager *m_net;
    QHash<QString, Proto::Weather> m_weather;   // ключ — «lat,lon» с тремя знаками
    bool m_fetching = false;
    QList<std::function<void()>> m_afterFetch;
};
