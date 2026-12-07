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
    property var manualGlyph: null    // уровни 0…100: камеры, штрих, кольцо, точка, сегменты снизу вверх
    property int recordingLevel: -1   // отдельная красная точка; -1 скрывает её на главной
    height: 272

    readonly property color body: "#0c0c0b"
    readonly property color edge: "#34322d"
    readonly property real px: Math.round((width - 120) / 2)   // левый край телефона
    readonly property real py: 12
    function glyphColor(index) {
        if (!manualGlyph)
            return Theme.text
        const light = Math.pow(manualGlyph[index] / 100, 0.69)
        return Qt.rgba((52 + 203 * light) / 255, (50 + 200 * light) / 255, (45 + 191 * light) / 255, 1)
    }
    function glyphValue(index) {
        const level = manualGlyph ? manualGlyph[index] : 0
        return level ? level + "%" : Lang.t("выкл.", "off")
    }

    component Callout: Item {
        id: c
        property bool flip: false
        property real lineY
        property real toX
        property string value
        property string label
        property bool showEndpoint: true
        Rectangle {
            x: c.flip ? c.toX : Theme.pageMargin
            y: c.lineY
            width: c.flip ? c.parent.width - Theme.pageMargin - c.toX : c.toX - Theme.pageMargin
            height: 1
            color: Theme.dim
        }
        Rectangle { visible: c.showEndpoint; x: c.toX - 2.5; y: c.lineY - 2; width: 5; height: 5; radius: 2.5; color: Theme.text }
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
        Rectangle { x: 12; y: 10; width: 42; height: 64; radius: 13; color: "transparent"; border.width: 3.5; border.color: hero.glyphColor(0) }
        Rectangle { x: 40; y: 8; width: 18; height: 42; color: hero.body }
        Rectangle { x: 25; y: 21; width: 16; height: 16; radius: 8; color: "#000000"; border.width: 1; border.color: hero.edge }
        Rectangle { x: 25; y: 47; width: 16; height: 16; radius: 8; color: "#000000"; border.width: 1; border.color: hero.edge }
        // косая полоса справа сверху
        Rectangle { x: 93; y: 13; width: 3.5; height: 30; radius: 1.75; color: hero.glyphColor(1); rotation: 37 }
        Rectangle {
            x: 98.2; y: 61.2; width: 3.6; height: 3.6; radius: 1.8
            visible: hero.recordingLevel >= 0
            color: Qt.tint("#342420", Qt.rgba(1, 0.21, 0.18, Math.pow(Math.max(0, hero.recordingLevel) / 100, 0.55)))
        }
        // кольцо вокруг катушки зарядки: два разрыва
        Rectangle { x: 20; y: 88; width: 80; height: 80; radius: 40; color: "transparent"; border.width: 3.5; border.color: hero.glyphColor(2) }
        Rectangle { x: 88; y: 98; width: 10; height: 10; color: hero.body; rotation: 35 }
        Rectangle { x: 26; y: 152; width: 10; height: 10; color: hero.body; rotation: 40 }
        // нижняя полоса — заряд
        Rectangle { x: 58.25; y: 196; width: 3.5; height: 30; radius: 1.75; color: hero.edge; visible: !hero.manualGlyph }
        Rectangle {
            visible: !hero.manualGlyph
            x: 58.25
            width: 3.5; radius: 1.75
            height: Math.max(3.5, 30 * Math.max(0, Math.min(1, hero.charge)))
            y: 226 - height
            color: Theme.amber
        }
        Repeater {
            model: hero.manualGlyph ? 8 : 0
            Rectangle {
                required property int index
                x: 58.25; y: 226 - (index + 1) * 3.75
                width: 3.5; height: 3.15; radius: 0.8
                color: hero.glyphColor(index + 4)
            }
        }
        Rectangle { x: 57.8; y: 234.8; width: 4.4; height: 4.4; radius: 2.2; color: hero.glyphColor(3) }
    }

    Callout { visible: !hero.manualGlyph; lineY: 64; toX: hero.px + 14; value: hero.wifiValue; label: hero.wifiLabel }
    Callout { visible: !hero.manualGlyph; lineY: 175; toX: hero.px + 26; value: hero.heatValue; label: Lang.t("процессор", "processor") }
    Callout { visible: !hero.manualGlyph; flip: true; lineY: 108; toX: hero.px + 98; value: hero.screenValue; label: hero.screenLabel }
    Callout { visible: !hero.manualGlyph; flip: true; lineY: 228; toX: hero.px + 60; value: hero.chargeValue; label: hero.chargeLabel }
    Callout { visible: !!hero.manualGlyph; lineY: 64; toX: hero.px + 14; value: hero.glyphValue(0); label: Lang.t("камеры", "cameras") }
    Callout { visible: !!hero.manualGlyph; flip: true; lineY: 37; toX: hero.px + 98; value: hero.glyphValue(1); label: Lang.t("штрих", "diagonal") }
    Callout {
        visible: !!hero.manualGlyph && hero.recordingLevel >= 0
        flip: true; lineY: 75; toX: hero.px + 100
        showEndpoint: false
        value: hero.recordingLevel > 0 ? hero.recordingLevel + "%" : Lang.t("выкл.", "off")
        label: Lang.t("красная точка", "recording light")
    }
    Callout { visible: !!hero.manualGlyph; lineY: 175; toX: hero.px + 27; value: hero.glyphValue(2); label: Lang.t("кольцо", "ring") }
    Callout {
        visible: !!hero.manualGlyph
        flip: true; lineY: 224; toX: hero.px + 60
        readonly property int count: hero.manualGlyph ? hero.manualGlyph.slice(4).filter(n => n > 0).length : 0
        value: count ? count + Lang.t(" из 8", " of 8") : Lang.t("выкл.", "off")
        label: Lang.t("полоса", "strip")
    }
    Callout { visible: !!hero.manualGlyph; lineY: 250; toX: hero.px + 60; value: hero.glyphValue(3); label: Lang.t("точка", "dot") }
}
