// Строка с выключателем: название, подпись, выключатель справа. nav — у строки есть свой экран (Wi-Fi, Bluetooth):
// касание по названию открывает его (opened), по выключателю — переключает (toggled). Без nav — вся строка переключает.
import QtQuick
import Naomi.Ui

Item {
    id: row
    property string title
    property string sub
    property bool on: false
    property bool nav: false
    signal toggled()
    signal opened()
    width: parent ? parent.width : 0
    height: 64

    Rectangle { width: parent.width; height: 1; color: Theme.surfaceHigh }
    Item {
        id: left
        width: parent.width - 70
        height: parent.height
        opacity: 1 - 0.45 * flash.level   // отклик — после отпускания (TapFlash)
        TapFlash { id: flash }
        Column {
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width
            spacing: 2
            Text {
                text: row.title + (row.nav ? "  ›" : "")
                font.family: Theme.soft
                font.variableAxes: Theme.softAxes
                font.pixelSize: 20
                color: Theme.text
            }
            Text {
                visible: row.sub !== ""
                width: parent.width
                elide: Text.ElideRight
                text: row.sub
                font.family: Theme.soft
                font.variableAxes: Theme.softAxes
                font.pixelSize: 14
                color: row.on ? Theme.amber : Theme.muted
            }
        }
        TapHandler { onTapped: { flash.go(); row.nav ? row.opened() : row.toggled() } }
    }
    SetSwitch {
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        on: row.on
        onToggled: row.toggled()
    }
}
