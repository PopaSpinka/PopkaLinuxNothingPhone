// Строка-переход «Настроек»: значок, название, состояние справа, «›». Высота под палец (54 точки и больше).
//   card — строка внутри карточки темы «Кольца»: значок янтарный, состояние обычным текстом, линия — между строками.
//   lit — что-то включено или подключено: значок и состояние янтарём. warn — красным (перезагрузка).
import QtQuick
import Naomi.Ui

Item {
    id: row
    property string icon
    property string title
    property string value
    property bool lit: false
    property bool card: false
    property bool warn: false
    property bool line: true
    property bool chevron: true
    signal opened()
    width: parent ? parent.width : 0
    height: 54
    opacity: 1 - 0.45 * flash.level   // гаснет, когда палец отпущен (TapFlash)
    TapFlash { id: flash }

    Rectangle { visible: row.line; width: parent.width; height: 1; color: row.card ? "#26251f" : Theme.surfaceHigh }
    SetIcon {
        id: ico
        visible: row.icon !== ""
        anchors.verticalCenter: parent.verticalCenter
        name: row.icon
        color: row.lit || row.card ? Theme.amber : Theme.muted
    }
    Text {
        id: name
        x: row.icon !== "" ? 40 : 0
        anchors.verticalCenter: parent.verticalCenter
        text: row.title
        font.family: Theme.soft
        font.variableAxes: Theme.softAxes
        font.pixelSize: 20
        font.weight: row.card ? Font.Medium : Font.Normal
        color: row.warn ? Theme.bad : Theme.text
    }
    Caps {
        visible: !row.card
        anchors.left: name.right; anchors.leftMargin: 14
        anchors.right: chev.left; anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        horizontalAlignment: Text.AlignRight
        elide: Text.ElideRight
        text: row.value
        font.pixelSize: 12
        font.letterSpacing: 1.6
        color: row.lit ? Theme.amber : Theme.dim
    }
    Text {
        visible: row.card
        anchors.left: name.right; anchors.leftMargin: 14
        anchors.right: chev.left; anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        horizontalAlignment: Text.AlignRight
        elide: Text.ElideRight
        text: row.value
        font.family: Theme.soft
        font.variableAxes: Theme.softAxes
        font.pixelSize: 14
        color: Theme.muted
    }
    SetIcon {
        id: chev
        visible: row.chevron
        width: row.chevron ? 20 : 0
        anchors.right: parent.right
        anchors.rightMargin: -4
        anchors.verticalCenter: parent.verticalCenter
        name: "chevron_right"
        size: 22
        color: Theme.dim
    }
    TapHandler { onTapped: { flash.go(); row.opened() } }
}
