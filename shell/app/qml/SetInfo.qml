// Строка-справка: название слева, значение справа (батарея, нагрузка, «о телефоне»). Не нажимается.
import QtQuick
import Naomi.Ui

Item {
    id: row
    property string key
    property string value
    width: parent ? parent.width : 0
    height: 50
    Rectangle { width: parent.width; height: 1; color: Theme.surfaceHigh }
    Text {
        id: k
        anchors.verticalCenter: parent.verticalCenter
        text: row.key
        font.family: Theme.soft
        font.variableAxes: Theme.softAxes
        font.pixelSize: 16
        color: Theme.muted
    }
    Text {
        anchors.left: k.right; anchors.leftMargin: 14
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        horizontalAlignment: Text.AlignRight
        elide: Text.ElideRight
        text: row.value
        font.family: Theme.soft
        font.variableAxes: Theme.softAxes
        font.pixelSize: 17
        color: Theme.text
    }
}
