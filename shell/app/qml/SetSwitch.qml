// Выключатель «Настроек»: пилюля 54 × 32, включён — цвет акцента и тёмный бегунок.
import QtQuick
import Naomi.Ui

Rectangle {
    id: sw
    property bool on: false
    property bool mixed: false
    signal toggled()
    width: 54; height: 32; radius: 16
    color: mixed ? Theme.amberEdge : on ? Theme.amber : "#26251f"
    Rectangle {
        width: 24; height: 24; radius: 12
        y: 4
        x: sw.mixed ? 15 : sw.on ? 26 : 4
        color: sw.mixed ? Theme.amber : sw.on ? "#000000" : Theme.muted
        Behavior on x { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
    }
    TapHandler { margin: 14; onTapped: sw.toggled() }
}
