// Кнопка действия в листах «Настроек» (подключить, забыть, отмена): плашка 52 точки. accent — главное действие.
import QtQuick
import Naomi.Ui

Rectangle {
    id: root
    property string text
    property bool accent: false     // enabled: false — тусклая и не нажимается (свойство Item)
    signal clicked()
    implicitHeight: 52
    implicitWidth: caption.implicitWidth + 40
    radius: 16
    color: accent ? Theme.amber : "#2e2d27"
    opacity: !enabled ? 0.4 : tap.pressed ? 0.7 : 1
    Text {
        id: caption
        anchors.centerIn: parent
        text: root.text
        font.family: Theme.soft
        font.variableAxes: Theme.softAxes
        font.pixelSize: 17
        font.weight: Font.Medium
        color: root.accent ? "#000000" : Theme.text
    }
    TapHandler { id: tap; onTapped: root.clicked() }
}
