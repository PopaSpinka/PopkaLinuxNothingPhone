// Верх главного экрана «Настроек», тема «Кольца»: батарея, память, тепло. Только для вида. Дуги перерисовываются,
// когда приходит новый замер (раз в 5 с). Кольцо «тепло» условное: полный круг — 80° процессора.
import QtQuick
import QtQuick.Shapes
import Naomi.Ui

Item {
    id: hero
    property real battery: 0     // 0…1
    property real memory: 0
    property real heat: 0
    property string batteryText
    property string memoryText
    property string heatText
    height: 190

    component Ring: Item {
        id: ring
        property real part
        property string value
        property string label
        width: 108; height: 136
        Rectangle { x: 4; y: 4; width: 100; height: 100; radius: 50; color: "transparent"; border.width: 8; border.color: Theme.surfaceHigh }
        Shape {
            width: 108; height: 108
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: Theme.amber
                strokeWidth: 8
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                PathAngleArc {
                    centerX: 54; centerY: 54; radiusX: 46; radiusY: 46
                    startAngle: -90
                    sweepAngle: 360 * Math.max(0.004, Math.min(1, ring.part))
                }
            }
        }
        Text {
            width: 108; height: 108
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            text: ring.value
            font.family: Theme.clock
            font.pixelSize: 24
            font.weight: Font.Medium
            color: Theme.text
        }
        Caps { anchors.horizontalCenter: parent.horizontalCenter; y: 118; text: ring.label; color: Theme.muted; font.pixelSize: 11 }
    }

    Row {
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width
        spacing: (width - 3 * 108) / 2
        Ring { part: hero.battery; value: hero.batteryText; label: Lang.t("батарея", "battery") }
        Ring { part: hero.memory; value: hero.memoryText; label: Lang.t("память", "memory") }
        Ring { part: hero.heat; value: hero.heatText; label: Lang.t("тепло", "heat") }
    }
}
