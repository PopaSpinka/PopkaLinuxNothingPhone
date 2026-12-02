// Верх главного экрана «Настроек», тема «Витрина»: спина Nothing Phone (1) с полосами Glyph и четыре сноски
// (сеть, тепло, экран, заряд). Только для вида — не нажимается. Нижняя полоса Glyph показывает заряд, как у
// настоящего телефона. Всё из прямоугольников: рисуется один раз, меняются только надписи и высота полосы заряда.
import QtQuick
import Naomi.Ui

Item {
    id: hero
    property string wifiValue
    property string wifiLabel
    property string heatValue
    property string screenValue
    property string screenLabel
    property string chargeValue
    property string chargeLabel
    property real charge: 0          // 0…1
    height: 272

    readonly property color body: "#0c0c0b"
    readonly property color edge: "#34322d"
    readonly property real px: Math.round((width - 120) / 2)   // левый край телефона
    readonly property real py: 12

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

    Item {   // телефон 120 × 250
        x: hero.px; y: hero.py
        width: 120; height: 250
        // Рисунок — одной готовой картинкой: при жесте «домой» страница едет на доли пикселя, и тонкие косые
        // полоски с вырезами каждый кадр ложились на пиксели по-новому — «глифы менялись» (замечание владельца,
        // 2 декабря 2026). Картинка перерисовывается, только когда меняется заряд.
        layer.enabled: true
        layer.smooth: true
        Rectangle { anchors.fill: parent; radius: 18; color: hero.body; border.width: 1.5; border.color: hero.edge }
        // полоса вокруг камер: скруглённая рамка с разрывом справа сверху
        Rectangle { x: 12; y: 10; width: 42; height: 64; radius: 13; color: "transparent"; border.width: 3.5; border.color: Theme.text }
        Rectangle { x: 40; y: 8; width: 18; height: 42; color: hero.body }
        Rectangle { x: 25; y: 21; width: 16; height: 16; radius: 8; color: "#000000"; border.width: 1; border.color: hero.edge }
        Rectangle { x: 25; y: 47; width: 16; height: 16; radius: 8; color: "#000000"; border.width: 1; border.color: hero.edge }
        // косая полоса справа сверху
        Rectangle { x: 93; y: 13; width: 3.5; height: 30; radius: 1.75; color: Theme.text; rotation: 37 }
        // кольцо вокруг катушки зарядки: два разрыва
        Rectangle { x: 20; y: 88; width: 80; height: 80; radius: 40; color: "transparent"; border.width: 3.5; border.color: Theme.text }
        Rectangle { x: 88; y: 98; width: 10; height: 10; color: hero.body; rotation: 35 }
        Rectangle { x: 26; y: 152; width: 10; height: 10; color: hero.body; rotation: 40 }
        // нижняя полоса — заряд
        Rectangle { x: 58.25; y: 196; width: 3.5; height: 30; radius: 1.75; color: hero.edge }
        Rectangle {
            x: 58.25
            width: 3.5; radius: 1.75
            height: Math.max(3.5, 30 * Math.max(0, Math.min(1, hero.charge)))
            y: 226 - height
            color: Theme.amber
        }
        Rectangle { x: 57.8; y: 234.8; width: 4.4; height: 4.4; radius: 2.2; color: Theme.text }
    }

    Callout { lineY: 64; toX: hero.px + 14; value: hero.wifiValue; label: hero.wifiLabel }
    Callout { lineY: 175; toX: hero.px + 26; value: hero.heatValue; label: Lang.t("процессор", "processor") }
    Callout { flip: true; lineY: 108; toX: hero.px + 98; value: hero.screenValue; label: hero.screenLabel }
    Callout { flip: true; lineY: 228; toX: hero.px + 60; value: hero.chargeValue; label: hero.chargeLabel }
}
