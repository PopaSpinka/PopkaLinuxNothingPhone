#include "proto.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrlQuery>

#include <cmath>
#include <cstring>

namespace Proto {

namespace {

constexpr quint8 Version = 1;

struct Reader
{
    const QByteArray &b;
    int i = 0;
    bool bad = false;
    int left() const { return b.size() - i; }
    quint8 u8()
    {
        if (i >= b.size()) { bad = true; return 0; }
        return quint8(b[i++]);
    }
    quint16 u16() { const quint16 lo = u8(); return quint16(lo | (u8() << 8)); }
    quint32 u32()
    {
        quint32 v = 0;
        for (int k = 0; k < 4; ++k)
            v |= quint32(u8()) << (8 * k);
        return v;
    }
    float f32() { const quint32 v = u32(); float f; std::memcpy(&f, &v, 4); return f; }
    QByteArray bytes(int n)
    {
        if (n < 0 || left() < n) { bad = true; i = b.size(); return {}; }
        const QByteArray out = b.mid(i, n);
        i += n;
        return out;
    }
};

struct Writer
{
    QByteArray data;
    void u8(int v) { data.append(char(quint8(v & 0xFF))); }
    void i16(int v) { const quint16 x = quint16(qint16(qBound(-32768, v, 32767))); u8(x & 0xFF); u8(x >> 8); }
    void u32(quint32 v) { for (int k = 0; k < 4; ++k) u8(int((v >> (8 * k)) & 0xFF)); }
    void f32(float f) { quint32 v; std::memcpy(&v, &f, 4); u32(v); }
};

QString cName(const QByteArray &raw)
{
    const int end = raw.indexOf('\0');
    return QString::fromUtf8(end < 0 ? raw : raw.left(end));
}

// небо Open-Meteo (код WMO) — четыре вида часов (weather.h)
bool snow(int wmo) { return (wmo >= 71 && wmo <= 77) || wmo == 85 || wmo == 86; }
int kind(int wmo)
{
    if (wmo <= 1) return 1;   // солнце
    if (wmo == 2) return 0;   // переменно
    if (wmo == 3 || wmo == 45 || wmo == 48 || snow(wmo)) return 2;   // облака
    return 3;                 // дождь
}

template <typename T> T at(const QList<T> &l, int i, T dflt) { return i >= 0 && i < l.size() ? l[i] : dflt; }

// имя города для часов: до 23 байт UTF-8, только целые буквы
QByteArray name24(const QString &name)
{
    QByteArray n = name.toUtf8().left(23);
    if (!n.isEmpty()) {   // последняя буква обрезана — убрать её целиком
        int i = n.size() - 1;
        while (i > 0 && (quint8(n[i]) & 0xC0) == 0x80)
            --i;
        const quint8 lead = quint8(n[i]);
        const int need = lead < 0x80 ? 1 : lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : 2;
        if (i + need > n.size())
            n.truncate(i);
    }
    n.append(QByteArray(24 - n.size(), '\0'));
    return n;
}

// один город (st_put_city): сейчас, ощущается, макс, мин, давление; небо, снег сейчас, снег по дням; первый час,
// снег по часам; 24 часа (небо, температура, давление − 900); 7 дней (небо, макс, мин)
void putCity(const Weather &x, bool f, Writer &w)
{
    auto t = [f](double c) { return std::isnan(c) ? None : int(std::round(f ? c * 9 / 5 + 32 : c)); };
    w.i16(t(x.now));
    w.i16(t(x.feels));
    w.i16(t(at(x.dayMax, 0, double(NAN))));
    w.i16(t(at(x.dayMin, 0, double(NAN))));
    w.i16(std::isnan(x.pressure) ? None : int(std::round(x.pressure)));
    int dsnow = 0;
    for (int j = 0; j < Days; ++j)
        if (snow(at(x.dayCodes, j, 3)))
            dsnow |= 1 << j;
    w.u8(kind(x.code));
    w.u8(snow(x.code) ? 1 : 0);
    w.u8(dsnow);
    quint32 hsnow = 0;
    for (int j = 0; j < Ahead; ++j)
        if (snow(at(x.hourCodes, j, 3)))
            hsnow |= 1u << j;
    w.u32(quint32(qMax<qint64>(0, x.t0)));
    w.u32(hsnow);
    for (int j = 0; j < Ahead; ++j) {
        w.u8(kind(at(x.hourCodes, j, 3)));
        w.i16(t(at(x.hourTemps, j, double(NAN))));
        const double p = at(x.hourPressure, j, double(NAN));
        w.u8(std::isnan(p) ? 0 : qBound(1, int(std::round(p)) - 900, 255));
    }
    for (int j = 0; j < Days; ++j) {
        w.u8(kind(at(x.dayCodes, j, 3)));
        w.i16(t(at(x.dayMax, j, double(NAN))));
        w.i16(t(at(x.dayMin, j, double(NAN))));
    }
}

double num(const QJsonValue &v) { return v.isDouble() ? v.toDouble() : NAN; }
int code(const QJsonValue &v) { return v.isDouble() ? v.toInt() : 3; }

} // namespace

Report parse(const QByteArray &bytes)
{
    Report rep;
    Reader r{bytes};
    if (r.u8() != 'P' || r.u8() != 'W' || r.u8() != Version)
        return rep;
    rep.percent = qint8(r.u8());
    rep.millivolts = r.u16();
    const quint8 flags = r.u8();
    rep.charging = flags & 1;
    rep.usb = flags & 2;
    rep.fahrenheit = flags & 4;
    const int n = qMin<int>(r.u8(), MaxCities);
    for (int k = 0; k < n; ++k) {
        City c;
        c.lat = r.f32();
        c.lon = r.f32();
        c.name = cName(r.bytes(24));
        rep.cities << c;
    }
    while (!r.bad && r.left() > 0) {
        const quint8 tag = r.u8();
        if (tag == 'U') {   // (блок станции: без длины)
            const quint32 u = r.u32(), e = r.u32();
            const int p = qint8(r.u8());
            rep.unplugged = u;
            rep.plugged = e;
            rep.unpluggedPercent = p;
            continue;
        }
        const int len = r.u8();
        const QByteArray block = r.bytes(len);
        if (r.bad)
            break;
        Reader b{block};
        switch (tag) {
        case 'V': rep.firmware = QString::fromUtf8(block); break;
        case 'B':
            if (len >= 1) {
                rep.round = b.u8() == 1 ? 1 : 0;
                rep.board = QString::fromUtf8(block.mid(1));
            }
            break;
        case 'L':
            if (len >= 5) {
                rep.linkState = b.u8();
                rep.linkPhone = b.u32();
            }
            break;
        default: break;   // шаги, пылесос, текст разработчика и блоки новых часов — пока не нужны
        }
    }
    rep.ok = !r.bad;
    if (rep.percent < 0)
        rep.percent = -1;
    return rep;
}

QByteArray answer(Status status, qint64 now, qint64 weatherAt, const QList<City> &cities, const QList<Weather> &weather,
                  bool fahrenheit, quint32 phoneId)
{
    Writer w;
    w.u8('P'); w.u8('S'); w.u8(Version);
    w.u8(status);
    w.u32(quint32(qMax<qint64>(0, now)));
    w.u32(quint32(qMax<qint64>(0, weatherAt)));
    const int n = status == Ok ? qMin(int(qMin(cities.size(), weather.size())), MaxCities) : 0;
    w.u8(n); w.u8(Ahead); w.u8(Days);
    w.u8(fahrenheit ? 1 : 0);   // флаги: бит 0 °F (бит 1 — текст разработчика: не просим)
    for (int k = 0; k < n; ++k)
        putCity(weather[k], fahrenheit, w);
    if (n > 0) {   // 'N': где каждый город и его имя
        w.u8('N'); w.u8(n * 32);
        for (int k = 0; k < n; ++k) {
            w.f32(float(cities[k].lat));
            w.f32(float(cities[k].lon));
            w.data.append(name24(cities[k].name));
        }
    }
    w.u8('P'); w.u8(4); w.u32(phoneId);   // 'P': чей ответ
    w.u8('C'); w.u8(4); w.u8(0); w.u8(0); w.u8(0); w.u8(0);   // 'C' (всегда последним): интервалы часов — свои
    return w.data;
}

QList<QByteArray> split(const QByteArray &data, int size)
{
    const int body = qMax(1, size - 2);
    const int count = qMax(1, int((data.size() + body - 1) / body));
    QList<QByteArray> out;
    for (int k = 0; k < count; ++k) {
        QByteArray p;
        p.append(char(k));
        p.append(char(count));
        p.append(data.mid(k * body, body));
        out << p;
    }
    return out;
}

bool Assembler::add(const QByteArray &piece, QByteArray *whole)
{
    if (piece.size() < 2)
        return false;
    const int index = quint8(piece[0]), count = quint8(piece[1]);
    if (index == 0)
        m_buf.clear();
    m_buf.append(piece.mid(2));
    if (index + 1 < count)
        return false;
    *whole = m_buf;
    m_buf.clear();
    return true;
}

QUrl forecastUrl(const QList<City> &cities)
{
    QStringList lat, lon;
    for (const City &c : cities) {
        lat << QString::number(c.lat, 'f', 4);
        lon << QString::number(c.lon, 'f', 4);
    }
    QUrl u("https://api.open-meteo.com/v1/forecast");
    QUrlQuery q;
    q.addQueryItem("latitude", lat.join(','));
    q.addQueryItem("longitude", lon.join(','));
    q.addQueryItem("current", "temperature_2m,apparent_temperature,weather_code,pressure_msl");
    q.addQueryItem("hourly", "weather_code,temperature_2m,pressure_msl");
    q.addQueryItem("daily", "weather_code,temperature_2m_max,temperature_2m_min");
    q.addQueryItem("timezone", "auto");
    q.addQueryItem("forecast_days", QString::number(Days));
    q.addQueryItem("forecast_hours", QString::number(Ahead));
    q.addQueryItem("timeformat", "unixtime");
    u.setQuery(q);
    return u;
}

QList<Weather> parseForecast(const QByteArray &json, qint64 now, bool *ok)
{
    *ok = false;
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    QJsonArray list;
    if (doc.isArray())
        list = doc.array();
    else if (doc.isObject())
        list.append(doc.object());
    else
        return {};
    QList<Weather> out;
    for (const QJsonValue &v : list) {
        const QJsonObject a = v.toObject(), cur = a["current"].toObject(), h = a["hourly"].toObject(),
                          d = a["daily"].toObject();
        if (cur.isEmpty() || h.isEmpty() || d.isEmpty())
            return {};
        Weather x;
        x.fetched = now;
        x.now = num(cur["temperature_2m"]);
        x.feels = num(cur["apparent_temperature"]);
        x.code = code(cur["weather_code"]);
        x.pressure = num(cur["pressure_msl"]);
        const QJsonArray times = h["time"].toArray();
        x.t0 = times.isEmpty() ? 0 : qint64(times.first().toDouble());
        for (const QJsonValue &c : h["weather_code"].toArray()) x.hourCodes << code(c);
        for (const QJsonValue &c : h["temperature_2m"].toArray()) x.hourTemps << num(c);
        for (const QJsonValue &c : h["pressure_msl"].toArray()) x.hourPressure << num(c);
        for (const QJsonValue &c : d["weather_code"].toArray()) x.dayCodes << code(c);
        for (const QJsonValue &c : d["temperature_2m_max"].toArray()) x.dayMax << num(c);
        for (const QJsonValue &c : d["temperature_2m_min"].toArray()) x.dayMin << num(c);
        out << x;
    }
    *ok = true;
    return out;
}

} // namespace Proto
