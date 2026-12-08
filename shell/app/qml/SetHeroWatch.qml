// Верх раздела «Часы» (docs/WATCH.md): часы PopkaWatch крупно — круглые 1.75 или прямоугольные 2.06, на «экране»
// заряд цифрами шрифтом часов; две сноски, как у «Батареи»: сколько на батарее и сколько осталось (на кабеле — прошлый
// забег и на сколько хватает полного заряда). Ниже — заряд за последние сутки (до 4 дней) столбиками: точка на визит,
// янтарная — часы на кабеле. Только для вида — не нажимается. Всё из прямоугольников; рисунок часов — готовой
// картинкой (layer), перерисовывается, только когда меняется заряд.
import QtQuick
import Naomi.Ui

Item {
    id: hero
    property bool round: true
    property int percent: -1            // −1 — не знаем
    property bool charging: false
    property string leftValue
    property string leftLabel
    property string rightValue
    property string rightLabel
    property var log: []                // {t, p, c}
    property real nowS: 0
    height: 360

    readonly property color body: "#0c0c0b"
    readonly property color edge: "#34322d"
    readonly property real cx: Math.round(width / 2)
    readonly property real cy: 112
    readonly property real face: round ? 168 : 150           // ширина корпуса
    readonly property real faceH: round ? 168 : 182

    component Callout: Item {
        id: c
        property bool flip: false
        property real lineY
        property real toX
        property string value
        property string label
        Rectangle {
            x: c.flip ? c.toX : Theme.pageMargin
            y: c.lineY
            width: c.flip ? c.parent.width - Theme.pageMargin - c.toX : c.toX - Theme.pageMargin
            height: 1
            color: Theme.dim
        }
        Rectangle { x: c.toX - 2.5; y: c.lineY - 2; width: 5; height: 5; radius: 2.5; color: Theme.text }
        Caps {
            id: lab
            x: c.flip ? c.parent.width - Theme.pageMargin - width : Theme.pageMargin
            y: c.lineY - height - 4
            text: c.label
            color: Theme.muted
            font.pixelSize: 11
            font.letterSpacing: 1.3
        }
        Text {
            x: c.flip ? c.parent.width - Theme.pageMargin - width : Theme.pageMargin
            y: lab.y - height
            text: c.value
            font.family: Theme.soft
            font.variableAxes: Theme.softAxes
            font.pixelSize: 17
            font.weight: Font.Medium
            color: Theme.text
        }
    }

    Item {
        anchors.fill: parent
        layer.enabled: true
        layer.smooth: true
        // ремешок
        Rectangle { x: hero.cx - 46; y: hero.cy - hero.faceH / 2 - 40; width: 92; height: 60; radius: 10; color: "#121210"; border.width: 1; border.color: hero.edge }
        Rectangle { x: hero.cx - 46; y: hero.cy + hero.faceH / 2 - 20; width: 92; height: 60; radius: 10; color: "#121210"; border.width: 1; border.color: hero.edge }
        // корпус и стекло
        Rectangle {
            x: hero.cx - hero.face / 2 - 8; y: hero.cy - hero.faceH / 2 - 8
            width: hero.face + 16; height: hero.faceH + 16
            radius: hero.round ? width / 2 : 46
            color: hero.body; border.width: 1.5; border.color: hero.edge
        }
        Rectangle {
            x: hero.cx - hero.face / 2; y: hero.cy - hero.faceH / 2
            width: hero.face; height: hero.faceH
            radius: hero.round ? width / 2 : 38
            color: "#000000"
        }
        // кнопка сбоку
        Rectangle { x: hero.cx + hero.face / 2 + 8; y: hero.cy - 18; width: 6; height: 36; radius: 3; color: hero.edge }
        // заряд на «экране»
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            y: hero.cy - height / 2 - 8
            text: hero.percent >= 0 ? hero.percent + "%" : "…"
            font.family: Theme.clock
            font.variableAxes: ({ "wght": 660, "ROND": 100 })
            font.pixelSize: 46
            color: hero.charging ? Theme.amber : Theme.text
        }
        // полоска заряда под цифрами
        Rectangle { x: hero.cx - 34; y: hero.cy + 26; width: 68; height: 6; radius: 3; color: hero.edge }
        Rectangle {
            x: hero.cx - 34; y: hero.cy + 26; height: 6; radius: 3
            width: Math.max(6, 68 * Math.max(0, hero.percent) / 100)
            color: hero.charging ? Theme.amber : hero.percent >= 0 && hero.percent <= 20 ? Theme.bad : Theme.text
            visible: hero.percent >= 0
        }
    }

    Callout { visible: hero.leftValue !== ""; lineY: hero.cy - 30; toX: hero.cx - hero.face / 2 - 8; value: hero.leftValue; label: hero.leftLabel }
    Callout { visible: hero.rightValue !== ""; flip: true; lineY: hero.cy + 44; toX: hero.cx + hero.face / 2 + 14; value: hero.rightValue; label: hero.rightLabel }

    // заряд по визитам: последние сутки (если точки есть раньше — до 4 дней)
    Item {
        id: chart
        x: Theme.pageMargin
        y: 262
        width: hero.width - 2 * Theme.pageMargin
        height: 70
        readonly property real t1: hero.nowS
        readonly property real t0: {
            let first = t1
            for (const pt of hero.log) first = Math.min(first, pt.t)
            return t1 - Math.min(4 * 86400, Math.max(86400, t1 - first))
        }
        Rectangle { y: chart.height; width: chart.width; height: 1; color: Theme.surfaceHigh }
        Rectangle { y: chart.height * 0.8; width: chart.width; height: 1; color: "#2a1b17" }   // 20 %
        Repeater {
            model: hero.log
            delegate: Rectangle {
                required property var modelData
                visible: modelData.t >= chart.t0
                x: Math.min(chart.width - 3, (modelData.t - chart.t0) / Math.max(1, chart.t1 - chart.t0) * chart.width - 1.5)
                width: 3
                height: Math.max(2, chart.height * modelData.p / 100)
                y: chart.height - height
                radius: 1.5
                color: modelData.c ? Theme.amber : Theme.muted
            }
        }
        Caps {
            visible: hero.log.length > 0
            y: chart.height + 6
            text: {
                const h = Math.round((chart.t1 - chart.t0) / 3600)
                return h >= 48 ? Math.round(h / 24) + Lang.t(" дн. назад", " days ago") : h + Lang.t(" ч назад", " h ago")
            }
            font.pixelSize: 10
        }
        Caps {
            visible: hero.log.length > 0
            anchors.right: parent.right
            y: chart.height + 6
            text: Lang.t("сейчас", "now")
            font.pixelSize: 10
        }
        Caps {
            anchors.horizontalCenter: parent.horizontalCenter
            y: chart.height + 6
            visible: hero.log.length === 0
            text: Lang.t("заряд по визитам — появится после первого", "charge by visit — after the first one")
            font.pixelSize: 10
        }
    }
}
