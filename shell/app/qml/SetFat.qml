// Толстый ползунок «Настроек» (яркость, громкость): плашка 58 точек, заливка по значению; вести можно с любого места.
// value 0…1 — снаружи; пока палец на ползунке, заливка идёт за пальцем (как NSlider).
import QtQuick
import Naomi.Ui

Item {
    id: root
    property real value: 0.5
    property string icon
    property string label
    property string note
    signal moved(real value)
    width: parent ? parent.width : 0
    height: 58
    property real live: -1
    readonly property real shown: live >= 0 ? live : value

    Rectangle { anchors.fill: parent; radius: 20; color: Theme.surface }
    Rectangle {
        height: parent.height
        width: Math.max(40, root.shown * parent.width)
        radius: 20
        color: Qt.rgba(Theme.amber.r, Theme.amber.g, Theme.amber.b, 0.2)
    }
    SetIcon { x: 18; anchors.verticalCenter: parent.verticalCenter; name: root.icon; color: Theme.text; size: 24 }
    Text {
        anchors.left: parent.left
        anchors.leftMargin: 54
        anchors.right: readout.left
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        text: root.label
        font.family: Theme.soft
        font.variableAxes: Theme.softAxes
        font.pixelSize: 18
        color: Theme.text
        elide: Text.ElideRight
    }
    Text {
        id: readout
        anchors.right: parent.right; anchors.rightMargin: 18
        anchors.verticalCenter: parent.verticalCenter
        text: root.note
        font.family: Theme.soft
        font.variableAxes: Theme.softAxes
        font.pixelSize: 14
        color: Theme.muted
    }
    DragHandler {
        target: null
        xAxis.enabled: true; yAxis.enabled: false
        onCentroidChanged: if (active) root.set(centroid.position.x)
        onActiveChanged: if (!active) root.live = -1
    }
    TapHandler { onTapped: (point) => { root.set(point.position.x); root.live = -1 } }
    function set(x) {
        const v = Math.max(0, Math.min(1, x / width))
        root.live = v
        root.moved(v)
    }
}
