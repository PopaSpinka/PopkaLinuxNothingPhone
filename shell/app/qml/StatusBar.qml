// Строка состояния в полосе выреза камеры (50 точек). Вид выбран владельцем 1 декабря 2026 из десяти макетов —
// С8 «Glyph» (docs/mockups/settings-mockups.html): время после глазка камеры, справа вместо значков три полоски
// Glyph, как на рисунке телефона в «Настройках»:
//   кольцо — Wi-Fi: светлое — подключён, тусклое — нет;
//   косая — сотовая сеть: длина светлой части — сила сигнала; без сети — вся тусклая;
//   прямая — батарея: длина янтарной части — заряд; ниже 15 % — красная.
// На главном экране (home → 1) вместо времени — дата и место погоды моноширинным: «ПН 7 ДЕК · БРУКЛИН»; само время —
// крупными точками в панели под полосой (WeatherPanel.qml, макет №5 «Две колонки», 7 декабря 2026). Смена — вместе с
// проявлением главного (ShellView: homeOpacity).
// Только для вида: касаний не берёт (шторку тянет зона над ней в ShellView). Всё из прямоугольников; меняется
// раз в минуту (время) и когда меняется заряд или сеть. Данные — naomiPhone (служба naomid).
import QtQuick
import Naomi.Ui

Item {
    id: bar
    property date now
    height: Theme.statusBarHeight

    readonly property color off: "#34322d"
    readonly property bool wifiOn: naomiPhone.wifi.state === "connected"
    readonly property bool cellOn: naomiPhone.cell.state === "registered" || naomiPhone.cell.state === "roaming"
    readonly property real signal: cellOn ? Math.max(0.15, Math.min(1, naomiPhone.cell.strength / 100)) : 0
    readonly property real charge: Math.max(0, Math.min(1, naomiPhone.battery.percent / 100))
    property real home: 0           // 0 — время, 1 — дата и место (главный экран)

    // глазок камеры Nothing Phone (1): круг Ø52,4 px, центр (115,5; 68,5) px панели 1080 × 2400 — в точках центр
    // (42; 25), правый край — 51,5 (config_mainBuiltInDisplayCutout у Android)
    Text {
        x: 61
        anchors.verticalCenter: parent.verticalCenter
        visible: bar.home > 0
        opacity: bar.home
        text: {
            const d = bar.now
            const day = Lang.en ? ["SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"][d.getDay()]
                                : ["ВС", "ПН", "ВТ", "СР", "ЧТ", "ПТ", "СБ"][d.getDay()]
            const mon = Lang.en ? ["JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"][d.getMonth()]
                                : ["ЯНВ", "ФЕВ", "МАР", "АПР", "МАЯ", "ИЮН", "ИЮЛ", "АВГ", "СЕН", "ОКТ", "НОЯ", "ДЕК"][d.getMonth()]
            return (Lang.en ? day + " " + mon + " " + d.getDate() : day + " " + d.getDate() + " " + mon)
                   + (Weather.hasPlace ? " · " + Weather.place.name.toUpperCase() : "")
        }
        font.family: "Adwaita Mono"
        font.pixelSize: 12
        font.letterSpacing: 0.5
        color: Theme.muted
    }

    Text {
        x: 54                       // правее глазка камеры
        visible: bar.home < 1
        opacity: 1 - bar.home
        anchors.verticalCenter: parent.verticalCenter
        text: Qt.formatTime(bar.now, "HH:mm")
        font.family: Theme.soft
        font.variableAxes: Theme.softAxes
        font.pixelSize: 17
        font.weight: Font.Medium
        color: Theme.text
    }

    Row {
        anchors.right: parent.right
        anchors.rightMargin: Theme.pageMargin + 2
        anchors.verticalCenter: parent.verticalCenter
        spacing: 13
        Item {   // кольцо с двумя разрывами
            width: 19; height: 19
            anchors.verticalCenter: parent.verticalCenter
            Rectangle { anchors.fill: parent; radius: 9.5; color: "transparent"; border.width: 3; border.color: bar.wifiOn ? Theme.text : bar.off }
            Rectangle { x: 14; y: 1; width: 4; height: 4; color: Theme.canvas; rotation: 40 }
            Rectangle { x: 0.5; y: 12.5; width: 4; height: 4; color: Theme.canvas; rotation: 30 }
        }
        Item {   // косая полоса: сигнал снизу вверх
            width: 12; height: 19
            anchors.verticalCenter: parent.verticalCenter
            Item {
                anchors.centerIn: parent
                width: 3; height: 19
                rotation: 33
                Rectangle { anchors.fill: parent; radius: 1.5; color: bar.off }
                Rectangle {
                    visible: bar.signal > 0
                    width: 3; radius: 1.5
                    height: Math.max(3, parent.height * bar.signal)
                    y: parent.height - height
                    color: Theme.text
                }
            }
        }
        Item {   // прямая полоса: заряд снизу вверх
            width: 3; height: 19
            anchors.verticalCenter: parent.verticalCenter
            Rectangle { anchors.fill: parent; radius: 1.5; color: bar.off }
            Rectangle {
                width: 3; radius: 1.5
                height: Math.max(3, parent.height * bar.charge)
                y: parent.height - height
                color: bar.charge < 0.15 && !naomiPhone.battery.charging ? Theme.bad : Theme.amber
            }
        }
    }
}
