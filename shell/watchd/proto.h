// naomi-watchd — протокол часов PopkaWatch (BLE), один в один с приложением для iPhone (PopkaStudio:
// ios/PopkaWatch/Model/Proto.swift, docs/iphone-app.md, «Протокол (версия 1)»). Часы — сервер GATT, телефон —
// клиент: подписался на report — часы шлют отчёт; телефон пишет ответ в answer. Оба — кусками [номер, всего] + байты.
// Числа little-endian.
//
// Отчёт: 'P' 'W' 1, заряд (int8, −1 — не знаю), мВ (u16), флаги (бит 0 — заряжаются, 1 — на USB, 2 — °F), города
// (число; у каждого lat, lon float и имя 24 байта), дальше блоки: 'U' (без длины: снят с кабеля, подключён снова —
// UTC с; процент тогда) и [тег, длина, байты]: 'V' версия, 'B' форма и плата, 'L' чей телефон; остальные пропускаются.
// Ответ: голова 16 байт ('P' 'S' 1, статус, время телефона, когда погода, число городов, 24, 7, флаги), по 152 байта
// на город, блок 'N' (города: место и имя), 'P' (номер этого телефона), 'C' (настройки разработчика, всегда последним).
#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QUrl>

namespace Proto {

constexpr int Ahead = 24;      // WX_AHEAD — часов прогноза
constexpr int Days = 7;        // WX_DAYS
constexpr int MaxCities = 6;   // WX_MAX
constexpr int None = -32768;   // WX_NONE — «нет числа»

inline const char *Service = "8b3c0101-7a1e-4b5d-9c2f-504f504b5354";
inline const char *ReportChar = "8b3c0102-7a1e-4b5d-9c2f-504f504b5354";   // часы → notify
inline const char *AnswerChar = "8b3c0103-7a1e-4b5d-9c2f-504f504b5354";   // телефон → write (с ответом)

struct City
{
    QString name;
    double lat = 0, lon = 0;
};

struct Report
{
    bool ok = false;           // разобран целиком
    int percent = -1;          // −1 — часы не знают
    int millivolts = 0;
    bool charging = false;
    bool usb = false;
    bool fahrenheit = false;   // единицы часов: погода им — в них
    QList<City> cities;
    qint64 unplugged = 0;      // забег от батареи (energy.h): снят с кабеля, UTC с (0 — нет)
    qint64 plugged = 0;        // …подключён снова (0 — ещё на батарее)
    int unpluggedPercent = -1;
    QString firmware;          // 'V'
    int round = -1;            // 'B': 1 — круглые (1.75C/G), 0 — 2.06; −1 — блока нет
    QString board;
    int linkState = -1;        // 'L': 0 open, 1 paired, 2 идёт привязка, 3 прощание (Unpair на часах); −1 — блока нет
    quint32 linkPhone = 0;     // …и номер телефона, который часы держат
};

Report parse(const QByteArray &bytes);

// Погода одного города — как её даёт Open-Meteo, в °C (единицы часов делаются при ответе). NaN — нет числа
struct Weather
{
    qint64 fetched = 0;        // UTC с
    double now = 0, feels = 0, pressure = 0;
    int code = 3;
    qint64 t0 = 0;             // первый час прогноза (UTC с)
    QList<int> hourCodes;
    QList<double> hourTemps, hourPressure;
    QList<int> dayCodes;       // сегодня первым
    QList<double> dayMax, dayMin;
};

enum Status { Ok = 0, Fetching = 1, NoWeather = 2 };

QByteArray answer(Status status, qint64 now, qint64 weatherAt, const QList<City> &cities, const QList<Weather> &weather,
                  bool fahrenheit, quint32 phoneId);

// куски: [номер, всего] + до size − 2 байт
QList<QByteArray> split(const QByteArray &data, int size);

class Assembler
{
public:
    // true — пришёл последний кусок, whole — сообщение целиком
    bool add(const QByteArray &piece, QByteArray *whole);
    void reset() { m_buf.clear(); }

private:
    QByteArray m_buf;
};

// Open-Meteo: тот же запрос, что у часов (wxfetch.h) и у приложения для iPhone
QUrl forecastUrl(const QList<City> &cities);
QList<Weather> parseForecast(const QByteArray &json, qint64 now, bool *ok);

} // namespace Proto
