// Отклик касания кнопки: загорается, когда палец ОТПУЩЕН, а не при нажатии (просьба владельца 2 декабря 2026).
// Нажал — ничего; отпустил — кнопка подсвечивается вместе с началом перехода и гаснет сама.
// Нажатие, ушедшее в прокрутку, кнопку не зажигает: TapHandler тогда не присылает tapped.
//   level — 0…1 для подсветки (opacity, цвет); go() — зажечь (звать из onTapped).
import QtQuick

Item {
    id: f
    property bool on: false
    property real level: on ? 1 : 0
    Behavior on level { NumberAnimation { duration: f.on ? 70 : 220; easing.type: Easing.OutCubic } }
    // держится дольше перехода между страницами (0,30 с): за уехавшим экраном гаснет уже невидимо
    Timer { id: hold; interval: 380; onTriggered: f.on = false }
    function go() { on = true; hold.restart() }
}
