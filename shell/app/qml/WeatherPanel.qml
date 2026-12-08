// Панель главного экрана под полосой камеры: большие точечные часы слева, погода справа, шесть часов вперёд снизу.
// Макет №5 «Две колонки» (shots/weather-variant5.html; выбор владельца 7 декабря 2026, без строки-подсказки и без
// пунктира над часами). Дата и место — в самой полосе камеры (StatusBar.qml, home). Данные — Weather (Naomi.Ui).
// Точки (часы, значки) рисует один Canvas: перерисовка — раз в минуту и когда пришла погода, не по кадрам.
// Размеры — с макета: 1 точка макета = 393/360 точки экрана.
import QtQuick
import Naomi.Ui

Item {
    id: root
    property date now: new Date()
    readonly property string mono: "Adwaita Mono"     // моноширинный с кириллицей (на телефоне есть)
    readonly property var wx: Weather.data
    readonly property real phase: Weather.moonPhase(now)
    readonly property string clock: Qt.formatTime(now, "HH:mm")     // как в строке состояния: 24 часа на обоих языках

    // точки часов: шаг и радиус
    readonly property real cp: 5.46
    readonly property real cr: 2.13
    function dotW(s, p) {
        let w = 0
        for (const ch of s) { const g = Weather.font5x7[ch]; w += (g ? g[0].length + 1 : 3) * p }
        return w - p
    }
    readonly property real clockX: 19.6
    readonly property real clockY: 61
    readonly property real colX: clockX + dotW(clock, cp) + 30.6     // правая колонка
    readonly property real hoursY: 131
    function hh(h) { return Lang.en ? ((h % 12) || 12) + (h < 12 ? "a" : "p") : (h < 10 ? "0" : "") + h }

    width: parent ? parent.width : 393
    height: hoursY + 70

    Canvas {
        id: dots
        anchors.fill: parent
        readonly property var deps: [root.clock, root.wx, Theme.amber, Theme.text, root.colX]
        onDepsChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            const dot = (x, y, r, color, a) => {
                ctx.globalAlpha = a
                ctx.fillStyle = color
                ctx.beginPath(); ctx.arc(x, y, r, 0, 2 * Math.PI); ctx.fill()
            }
            // часы
            let cx = root.clockX
            for (const ch of root.clock) {
                const g = Weather.font5x7[ch]
                if (!g) { cx += 3 * root.cp; continue }
                for (let i = 0; i < 7; i++) for (let j = 0; j < g[i].length; j++)
                    if (g[i][j] === "#") dot(cx + j * root.cp + root.cp / 2, root.clockY + i * root.cp + root.cp / 2, root.cr, Theme.text, 1)
                cx += (g[0].length + 1) * root.cp
            }
            // значок 12 × 12: шаг p, левый верх (x, y)
            const icon = (code, day, x, y, p) => {
                const g = Weather.icon(code, day, root.phase), r = p * 0.38
                for (let j = 0; j < 12; j++) for (let i = 0; i < 12; i++) {
                    const v = g[j][i]
                    if (v === 0) continue
                    dot(x + i * p + p / 2, y + j * p + p / 2, v >= 1 ? r : r * 0.8, v === 2 ? Theme.amber : Theme.text,
                        v >= 1 ? 1 : v === 0.25 ? 0.3 : 0.1)
                }
            }
            if (root.wx) {
                icon(root.wx.code, root.wx.day, root.colX, 59, 1.75)
                root.wx.hours.forEach((h, i) => icon(h.code, h.day, 19.6 + i * 60, root.hoursY + 17.5, 1.96))
            }
            ctx.globalAlpha = 1
        }
    }

    // черта между часами и погодой
    Rectangle { x: root.colX - 15.3; y: 59; width: 1; height: 46; color: "#333333" }

    // правая колонка: температура, что на улице, ощущается · день
    Text {
        x: root.colX + (root.wx ? 26 : 0); y: 59
        text: Weather.hasPlace ? Weather.deg(root.wx ? root.wx.t : null) : Lang.t("ПОГОДА", "WEATHER")
        font.family: root.mono; font.pixelSize: 16
        color: Theme.text
    }
    Text {
        x: root.colX; y: 84
        width: root.width - root.colX - 12
        elide: Text.ElideRight
        text: !Weather.hasPlace ? Lang.t("ЗАДАЙ МЕСТО", "SET A PLACE")
            : root.wx ? Weather.sky(root.wx.code, root.wx.day).toUpperCase() : Lang.t("ЗАГРУЖАЮ…", "LOADING…")
        font.family: root.mono; font.pixelSize: 12; font.letterSpacing: 0.5
        color: Theme.text
    }
    Text {
        x: root.colX; y: 101
        width: root.width - root.colX - 12
        elide: Text.ElideRight
        text: !Weather.hasPlace ? Lang.t("НАСТРОЙКИ › СИСТЕМА", "SETTINGS › SYSTEM")
            : root.wx ? Lang.t("ОЩ ", "FL ") + Weather.deg(root.wx.feels) + "  ↑" + Weather.deg(root.wx.hi) + " ↓" + Weather.deg(root.wx.lo) : ""
        font.family: root.mono; font.pixelSize: 11; font.letterSpacing: 0.4
        color: Theme.muted
    }

    // шесть часов вперёд: час, значок (Canvas), температура, вероятность осадков — от 30 %
    Repeater {
        model: root.wx ? root.wx.hours : []
        Item {
            required property var modelData
            required property int index
            x: 19.6 + index * 60; y: root.hoursY
            Text { text: root.hh(modelData.h); font.family: root.mono; font.pixelSize: 12; color: Theme.muted }
            Text { y: 43.7; text: Weather.deg(modelData.t); font.family: root.mono; font.pixelSize: 12; color: Theme.text }
            Text {
                y: 59; visible: modelData.pop >= 30
                text: modelData.pop + "%"; font.family: root.mono; font.pixelSize: 11; color: Theme.amber
            }
        }
    }
}
