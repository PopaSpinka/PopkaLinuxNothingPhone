// Верх раздела «Батарея» (макет 01 «Глиф», выбор владельца 2 декабря 2026, docs/mockups/battery-mockups.html):
// низ спины Nothing Phone (1) крупно. Нижняя полоса Glyph — шкала заряда 0…100 %, янтарные засечки — коридор
// режима (от «снова с» до «заряжать до»). Три сноски, как на главной «Витрины»: коридор, ток, тепло батареи.
// Только для вида — не нажимается. Всё из прямоугольников; рисунок — одной готовой картинкой (layer), как в
// SetHeroPhone: перерисовывается, только когда меняется заряд или коридор.
import QtQuick
import Naomi.Ui

Item {
    id: hero
    property real level: 0           // 0…100
    property int up: 100             // коридор: заряжать до…
    property int lo: 0               // …и снова с
    property bool band: true         // коридор показывать (есть управление зарядом и предел ниже 100 %)
    property bool hot: false         // пауза из-за жары: заливка красная
    property string bandValue
    property string bandLabel
    property string currentValue
    property string currentLabel
    property string tempValue
    height: 330
    clip: true

    readonly property color body: "#0c0c0b"
    readonly property color edge: "#34322d"
    readonly property real cx: Math.round(width / 2)      // ось полосы
    readonly property real y0: 96                         // верх шкалы
    readonly property real span: 176                      // её высота
    function yOf(p) { return y0 + span * (1 - Math.max(0, Math.min(100, p)) / 100) }
    readonly property real yLevel: yOf(level)
    readonly property real yUp: yOf(up)
    readonly property real yLo: yOf(lo)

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
        // корпус: уходит за верх рисунка
        Rectangle {
            x: hero.cx - 115; y: -60; width: 230; height: 376; radius: 36
            color: hero.body; border.width: 1.5; border.color: hero.edge
        }
        // низ кольца вокруг катушки зарядки
        Rectangle {
            x: hero.cx - 76; y: -106; width: 152; height: 152; radius: 76
            color: "transparent"; border.width: 5; border.color: Theme.text
        }
        // коридор
        Rectangle {
            visible: hero.band
            x: hero.cx - 10; y: hero.yUp; width: 20; height: Math.max(3, hero.yLo - hero.yUp)
            color: Theme.amberFaint
        }
        Rectangle { visible: hero.band; x: hero.cx - 10; y: hero.yUp - 0.75; width: 20; height: 1.5; color: Theme.amber }
        Rectangle { visible: hero.band; x: hero.cx - 10; y: hero.yLo - 0.75; width: 20; height: 1.5; color: Theme.amber }
        // полоса Glyph: дорожка и заряд
        Rectangle { x: hero.cx - 3; y: hero.y0; width: 6; height: hero.span; radius: 3; color: hero.edge }
        Rectangle {
            x: hero.cx - 3; width: 6; radius: 3
            y: Math.min(hero.yLevel, hero.y0 + hero.span - 6)
            height: hero.y0 + hero.span - y
            color: hero.hot ? Theme.bad : Theme.amber
        }
        Rectangle { x: hero.cx - 4; y: 290; width: 8; height: 8; radius: 4; color: Theme.text }
    }

    Callout {
        visible: hero.band
        lineY: Math.max(66, (hero.yUp + hero.yLo) / 2)
        toX: hero.cx - 10
        value: hero.bandValue
        label: hero.bandLabel
    }
    Callout { flip: true; lineY: Math.min(hero.yLevel, 262); toX: hero.cx + 10; value: hero.currentValue; label: hero.currentLabel }
    Callout { lineY: 294; toX: hero.cx - 4; value: hero.tempValue; label: Lang.t("батарея", "battery") }
}
