// Значок «Настроек»: Material Symbols Rounded по имени (лигатура шрифта: "wifi", "bluetooth"…), тонкий контур.
import QtQuick
import Naomi.Ui

Text {
    property string name
    property int size: 26
    width: size; height: size
    horizontalAlignment: Text.AlignHCenter
    verticalAlignment: Text.AlignVCenter
    text: name
    font.family: "Material Symbols Rounded"
    font.pixelSize: size
    font.variableAxes: ({ "FILL": 0, "wght": 300 })
    color: Theme.muted
}
