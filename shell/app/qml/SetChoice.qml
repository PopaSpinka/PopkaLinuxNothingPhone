// Выбор одного из нескольких: подпись и полоса кнопок (частота, гашение экрана, AOD). current — номер выбранного.
import QtQuick
import Naomi.Ui

Item {
    id: root
    property string title
    property string note
    property var options: []
    property int current: -1
    property color noteColor: Theme.dim
    property bool faded: false       // тускло: экран не на связи
    signal picked(int index)
    signal noteTapped()
    width: parent ? parent.width : 0
    height: 100

    Rectangle { width: parent.width; height: 1; color: Theme.surfaceHigh }
    Text {
        y: 12
        id: titleText
        width: parent.width - noteText.width - 12
        elide: Text.ElideRight
        text: root.title
        font.family: Theme.soft
        font.variableAxes: Theme.softAxes
        font.pixelSize: 16
        color: Theme.muted
    }
    Text {
        id: noteText
        y: 14
        anchors.right: parent.right
        text: root.note
        font.family: Theme.soft
        font.variableAxes: Theme.softAxes
        font.pixelSize: 13
        color: root.noteColor
        TapHandler { margin: 12; onTapped: root.noteTapped() }
    }
    Rectangle {
        id: seg
        opacity: root.faded ? 0.45 : 1
        y: 40
        width: parent.width
        height: 50
        radius: 16
        color: Theme.surface
        Repeater {
            model: root.options
            delegate: Item {
                id: cell
                required property int index
                required property string modelData
                readonly property bool sel: root.current === index
                x: Math.round(index * seg.width / root.options.length)
                width: Math.round((index + 1) * seg.width / root.options.length) - x
                height: seg.height
                Rectangle {
                    visible: cell.sel
                    anchors.fill: parent
                    anchors.margins: 4
                    radius: 12
                    color: Theme.amber
                }
                Text {
                    anchors.centerIn: parent
                    text: cell.modelData
                    font.family: Theme.soft
                    font.variableAxes: Theme.softAxes
                    font.pixelSize: 16
                    font.weight: cell.sel ? Font.Medium : Font.Normal
                    color: cell.sel ? "#000000" : Theme.text
                }
                TapHandler { onTapped: root.picked(cell.index) }
            }
        }
    }
}
