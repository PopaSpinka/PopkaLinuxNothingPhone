// Погода для главного экрана (панель WeatherPanel.qml, решение владельца 7 декабря 2026 — макет №5 «Две колонки»).
// Место выбирают в «Настройки» → «Система» → «Погода» (SetWeatherPage.qml): индекс или город → список → строка.
// Помнится в ~/.config/naomi/weather.ini. Данные — Open-Meteo (open-meteo.com, без ключа, CC BY 4.0): сейчас,
// ощущается, самая высокая и низкая за день, шесть следующих часов (значок, температура, вероятность осадков).
// Поиск места: по индексу США — zippopotam.us (точная точка индекса) и геокодер Open-Meteo; по названию — геокодер.
//
// Своего таймера нет (в главном потоке оболочки работы по таймеру не держим, docs/SMOOTH.md): оболочка зовёт
// touch(), когда меняются её часы (раз в минуту при включённом экране) и когда загорается экран; запрос уходит,
// только если данным больше 30 минут. Экран погашен — ничего не спрашивается.
pragma Singleton
import QtQuick
import QtCore

QtObject {
    id: w

    property Settings place: Settings {
        location: StandardPaths.writableLocation(StandardPaths.GenericConfigLocation) + "/naomi/weather.ini"
        category: "place"
        property string name: ""        // как назвать место («Бруклин»)
        property string zip: ""         // индекс, если искали по нему
        property real lat: 0
        property real lon: 0
    }
    readonly property bool hasPlace: place.name !== ""

    // {t, feels, code, day, hi, lo, hours: [{h, t, code, day, pop}]}; null — ещё нет
    property var data: null
    property double got: 0              // когда пришли данные, мс
    property double asked: 0            // когда спросили в последний раз, мс
    property bool busy: false

    function touch() {
        const now = Date.now()
        if (!hasPlace || busy) return
        if (data && now - got < 30 * 60 * 1000) return
        if (now - asked < 2 * 60 * 1000) return   // нет связи — не чаще раза в 2 минуты
        fetch()
    }
    function fetch() {
        if (!hasPlace) return
        busy = true
        asked = Date.now()
        const x = new XMLHttpRequest()
        x.onreadystatechange = () => {
            if (x.readyState !== XMLHttpRequest.DONE) return
            busy = false
            if (x.status !== 200) return
            try {
                const j = JSON.parse(x.responseText), c = j.current, H = j.hourly
                const i0 = H.time.indexOf(c.time.slice(0, 13) + ":00"), hours = []
                for (let i = Math.max(0, i0 + 1); i < H.time.length && hours.length < 6; i++)
                    hours.push({ h: +H.time[i].slice(11, 13), t: H.temperature_2m[i], code: H.weather_code[i],
                                 day: H.is_day[i], pop: H.precipitation_probability[i] ?? 0 })
                w.data = { t: c.temperature_2m, feels: c.apparent_temperature, code: c.weather_code, day: c.is_day,
                           hi: j.daily.temperature_2m_max[0], lo: j.daily.temperature_2m_min[0], hours: hours }
                w.got = Date.now()
            } catch (e) { console.warn("naomi: погода не разобрана:", e) }
        }
        x.open("GET", "https://api.open-meteo.com/v1/forecast?latitude=" + place.lat + "&longitude=" + place.lon
               + "&current=temperature_2m,apparent_temperature,weather_code,is_day"
               + "&hourly=temperature_2m,weather_code,is_day,precipitation_probability"
               + "&daily=temperature_2m_max,temperature_2m_min&timezone=auto&forecast_days=2")
        x.send()
    }
    function choose(p) {
        place.name = p.name; place.zip = p.zip ?? ""; place.lat = p.lat; place.lon = p.lon
        data = null; got = 0; asked = 0
        fetch()
    }

    // поиск места: done(list) — [{name, zip, lat, lon, where}]; where — область и страна для подписи
    property int searchN: 0
    function search(q, done) {
        q = q.trim()
        const n = ++searchN
        if (q.length < 2) { done([]); return }
        const out = [], zip = /^\d{5}$/.test(q) ? q : ""
        let left = zip ? 2 : 1
        const finish = () => {
            if (--left !== 0 || n !== searchN) return
            // точка индекса называется по-английски (zippopotam): имя — от города геокодера с тем же индексом
            const z = out.find(p => p.point), town = out.find(p => !p.point && p.codes.includes(zip))
            if (z && town) z.name = town.name
            done(out)
        }
        if (zip) {
            const z = new XMLHttpRequest()
            z.onreadystatechange = () => {
                if (z.readyState !== XMLHttpRequest.DONE) return
                try {
                    if (z.status === 200) {
                        const j = JSON.parse(z.responseText), p = j.places[0]
                        out.unshift({ name: p["place name"], zip: zip, lat: +p.latitude, lon: +p.longitude, point: true,
                                      where: p["state abbreviation"] + " " + zip + " · " + Lang.t("точка индекса", "zip point") })
                    }
                } catch (e) {}
                finish()
            }
            z.open("GET", "https://api.zippopotam.us/us/" + zip)
            z.send()
        }
        const g = new XMLHttpRequest()
        g.onreadystatechange = () => {
            if (g.readyState !== XMLHttpRequest.DONE) return
            try {
                if (g.status === 200)
                    for (const r of (JSON.parse(g.responseText).results ?? []))
                        out.push({ name: r.name, zip: zip, lat: r.latitude, lon: r.longitude, codes: r.postcodes ?? [],
                                   where: [r.admin1, r.country].filter(s => s).join(", ") })
            } catch (e) {}
            finish()
        }
        g.open("GET", "https://geocoding-api.open-meteo.com/v1/search?count=8&format=json&language=" + Lang.code
               + "&name=" + encodeURIComponent(q))
        g.send()
    }

    // ---------- слова и значки ----------
    function kind(code) {
        if (code <= 1) return "clear"
        if (code === 2) return "partly"
        if (code === 3) return "cloudy"
        if (code === 45 || code === 48) return "fog"
        if (code >= 51 && code <= 57) return "drizzle"
        if ((code >= 61 && code <= 67) || (code >= 80 && code <= 82)) return "rain"
        if ((code >= 71 && code <= 77) || code === 85 || code === 86) return "snow"
        return "storm"
    }
    function sky(code, day) {
        const k = kind(code)
        if (k === "clear") return code === 1 ? Lang.t("почти ясно", "mostly clear") : day ? Lang.t("ясно", "clear") : Lang.t("ясная ночь", "clear night")
        if (k === "partly") return day ? Lang.t("переменная облачность", "partly cloudy") : Lang.t("луна в облаках", "moon behind clouds")
        if (k === "rain") return code === 65 || code >= 80 ? Lang.t("ливень", "heavy rain") : Lang.t("дождь", "rain")
        return ({ cloudy: Lang.t("пасмурно", "overcast"), fog: Lang.t("туман", "fog"), drizzle: Lang.t("морось", "drizzle"),
                  snow: Lang.t("снег", "snow"), storm: Lang.t("гроза", "thunderstorm") })[k]
    }
    // «+6°», «−2°», «0°»
    function deg(v) {
        if (v === undefined || v === null) return "—°"
        const r = Math.round(v)
        return r === 0 ? "0°" : (r > 0 ? "+" : "−") + Math.abs(r) + "°"
    }
    // фаза луны: 0 — новолуние, 0,5 — полнолуние (от новолуния 6 января 2000, 18:14 UTC; синодический месяц)
    function moonPhase(d) {
        const syn = 29.530588853
        let p = ((d.getTime() - Date.UTC(2000, 0, 6, 18, 14)) / 864e5) % syn / syn
        return p < 0 ? p + 1 : p
    }

    // значок 12 × 12 точек: массив строк чисел — 0 погасшая, 0.15 / 0.25 тёмная сторона луны, 1 горит, 2 акцент
    readonly property var cloudS: ["....###...", "..#######.", ".#########", "##########", "##########", ".########."]
    function icon(code, day, phase) {
        const k = kind(code), g = []
        for (let y = 0; y < 12; y++) g.push([0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0])
        const put = (pts, v) => pts.forEach(p => { g[p[1]][p[0]] = v })
        const disk = (cx, cy, R, moon) => {
            let ph = phase
            const il = (1 - Math.cos(2 * Math.PI * ph)) / 2
            if (il < 0.28) ph = ph <= 0.5 ? 0.18 : 0.82   // тонкий серп точками не виден
            for (let y = 0; y < 12; y++) for (let x = 0; x < 12; x++) {
                const nx = (x - cx) / R, ny = (y - cy) / R
                if (nx * nx + ny * ny > 1) continue
                if (!moon) { g[y][x] = 1; continue }
                const e = Math.sqrt(1 - ny * ny), c = Math.cos(2 * Math.PI * ph)
                const lit = ph <= 0.5 ? nx > e * c : nx < -e * c
                g[y][x] = lit ? 1 : (nx * nx + ny * ny > 0.55 ? 0.25 : 0.15)
            }
        }
        const rays = (cx, cy, r1, r2) => {
            for (let y = 0; y < 12; y++) for (let x = 0; x < 12; x++) {
                const dx = x - cx, dy = y - cy, d = Math.hypot(dx, dy)
                if (d < r1 || d > r2) continue
                const a = (Math.atan2(dy, dx) * 180 / Math.PI + 360) % 45
                if (a < 9 || a > 36) g[y][x] = 1
            }
        }
        const stamp = (ox, oy, halo) => {
            const on = (x, y) => { const r = cloudS[y - oy]; return r !== undefined && r[x - ox] === "#" }
            if (halo) for (let y = 0; y < 12; y++) for (let x = 0; x < 12; x++)
                if (!on(x, y) && (on(x + 1, y) || on(x - 1, y) || on(x, y + 1) || on(x, y - 1))) g[y][x] = 0
            for (let y = 0; y < 12; y++) for (let x = 0; x < 12; x++) if (on(x, y)) g[y][x] = 1
        }
        const body = (cx, cy, R) => { if (day) { disk(cx, cy, R * 0.62, false); rays(cx, cy, R * 0.95, R * 1.35) } else disk(cx, cy, R, true) }
        if (k === "clear") { if (day) { disk(5.5, 5.5, 2.7, false); rays(5.5, 5.5, 4.1, 5.7) } else disk(6, 6, 5.3, true) }
        else if (k === "partly") { body(4, 3.6, 3.4); stamp(2, 5, true) }
        else if (k === "cloudy") { stamp(0, 1, false); stamp(2, 4, true) }
        else if (k === "fog") {
            for (const [y, a, b] of [[2, 1, 8], [5, 3, 10], [8, 0, 7], [11, 3, 7]]) for (let x = a; x <= b; x++) g[y][x] = 1
            g[8][9] = 1; g[8][10] = 1
        } else {
            body(9, 2.6, 2.6)
            stamp(0, 2, true)
            if (k === "rain") put([[2, 9], [1, 11], [5, 9], [4, 11], [8, 9], [7, 11]], 2)
            if (k === "drizzle") put([[2, 9], [5, 10], [8, 9]], 2)
            if (k === "snow") put([[1, 9], [4, 10], [7, 9], [2, 11], [6, 11], [9, 11]], 1)
            if (k === "storm") put([[5, 8], [4, 9], [5, 9], [6, 9], [5, 10], [4, 11]], 2)
        }
        return g
    }

    // точечный шрифт 5 × 7 (часы на главном): строки сверху вниз
    readonly property var font5x7: ({
        "0": [".###.", "#...#", "#..##", "#.#.#", "##..#", "#...#", ".###."],
        "1": ["..#..", ".##..", "..#..", "..#..", "..#..", "..#..", ".###."],
        "2": [".###.", "#...#", "....#", "...#.", "..#..", ".#...", "#####"],
        "3": ["#####", "...#.", "..#..", "...#.", "....#", "#...#", ".###."],
        "4": ["...#.", "..##.", ".#.#.", "#..#.", "#####", "...#.", "...#."],
        "5": ["#####", "#....", "####.", "....#", "....#", "#...#", ".###."],
        "6": ["..##.", ".#...", "#....", "####.", "#...#", "#...#", ".###."],
        "7": ["#####", "....#", "...#.", "..#..", ".#...", ".#...", ".#..."],
        "8": [".###.", "#...#", "#...#", ".###.", "#...#", "#...#", ".###."],
        "9": [".###.", "#...#", "#...#", ".####", "....#", "...#.", ".##.."],
        ":": [".", "#", ".", ".", ".", "#", "."]
    })
}
