// «Настройки» → «Батарея» → «Здоровье» (к варианту 08, выбор пользователя 21 ноября 2026): кольцо — сколько ёмкости
// осталось от паспортной, рядом ёмкость, циклы, сопротивление, напряжение покоя и счётчики тепла самой батареи (сколько
// она провела тёплой и почти полной — путь к вздутию; хранятся в её памяти и только растут), когда последний раз была
// 100 % и когда калибровка; ниже — неделя заряда и мощности (тот же график, что в окне батареи на панели). Данные —
// naomid: Charge.Health() и Battery.History(), при входе в раздел и раз в минуту, пока он виден.
import QtQuick
import QtQuick.Shapes
import ".."
import Naomi.Ui as Ui

Item {
    id: page
    property var sw
    property var health: ({})
    property var history: null
    readonly property bool ready: health.fullMah !== undefined
    readonly property int capPct: ready && health.designMah > 0 ? Math.round(health.fullMah / health.designMah * 100) : 0
    // последний 100 %: что видела служба заряда, а нет — по истории UPower (служба могла начать позже)
    readonly property real lastFull: health.lastFull > 0 ? health.lastFull : history && history.lastFull > 0 ? history.lastFull : 0
    implicitHeight: col.height

    function load() {
        naomiPhone.charge.call("Health", [], h => page.health = h)
        naomiPhone.battery.call("History", [7 * 86400, 168], h => page.history = h)
    }
    Timer {
        interval: 60000
        running: page.visible
        repeat: true
        triggeredOnStart: true
        onTriggered: page.load()
    }

    function day(t) { return Ui.Lang.day(t) }
    // тысячи: по-русски через пробел, по-английски через запятую
    function grp(v) { return String(Math.round(v)).replace(/\B(?=(\d{3})+(?!\d))/g, Ui.Lang.en ? "," : " ") }
    // секунды → «93 сут», «6 ч», «40 мин»
    function span(s) {
        return s >= 2 * 86400 ? Math.round(s / 86400) + Ui.Lang.t(" сут", " d") : s >= 3600 ? Math.round(s / 3600) + Ui.Lang.t(" ч", " h")
             : s > 0 ? Math.round(s / 60) + Ui.Lang.t(" мин", " min") : "0"
    }
    function swell(t) {
        const r = (health.swelling || []).find(x => x.tempC === t)
        return r ? span(r.chargeS + r.dischargeS) : Ui.Lang.t("нет данных", "no data")
    }

    component Label: Text {
        font.family: DeskStyle.mono
        font.pixelSize: 12
        font.letterSpacing: 12 * 0.12
        color: DeskStyle.muted
    }
    component Meta: Text {
        wrapMode: Text.Wrap
        lineHeight: 1.3
        font.family: DeskStyle.mono
        font.pixelSize: 12
        color: DeskStyle.dim
    }
    component Line: Rectangle { height: 1; color: DeskStyle.amberA(DeskStyle.line) }

    Column {
        id: col
        width: page.width
        spacing: 20

        Item {
            width: col.width
            height: 30
            BackButton { id: back; text: Ui.Lang.t("Батарея", "Battery"); onClicked: page.sw.page = "battery" }
            Head {
                x: back.width + 14; y: (30 - height) / 2
                width: col.width - x
                title: Ui.Lang.t("ЗДОРОВЬЕ", "HEALTH")
                info: page.ready ? page.capPct + Ui.Lang.t(" % ёмкости · ", "% capacity · ") + page.health.cycles + " "
                                 + Ui.Lang.n(page.health.cycles, "цикл", "цикла", "циклов", "cycle", "cycles") : ""
            }
        }
        Row {
            spacing: 26
            Column {
                width: 180
                spacing: 12
                Item {   // кольцо ёмкости
                    width: 150; height: 150
                    anchors.horizontalCenter: parent.horizontalCenter
                    Shape {
                        anchors.fill: parent
                        preferredRendererType: Shape.CurveRenderer
                        ShapePath {
                            strokeColor: Qt.rgba(1, 1, 1, 0.06)
                            strokeWidth: 9
                            fillColor: "transparent"
                            PathAngleArc { centerX: 75; centerY: 75; radiusX: 64; radiusY: 64; startAngle: 0; sweepAngle: 360 }
                        }
                        ShapePath {
                            strokeColor: DeskStyle.amber
                            strokeWidth: 9
                            fillColor: "transparent"
                            capStyle: ShapePath.FlatCap
                            PathAngleArc { centerX: 75; centerY: 75; radiusX: 64; radiusY: 64; startAngle: -90; sweepAngle: 3.6 * page.capPct }
                        }
                    }
                    Column {
                        anchors.centerIn: parent
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: page.ready ? page.capPct + "%" : "…"
                            font.family: DeskStyle.sans
                            font.pixelSize: 38
                            font.weight: Font.ExtraLight
                            color: DeskStyle.text
                        }
                        Label { anchors.horizontalCenter: parent.horizontalCenter; text: Ui.Lang.t("ЁМКОСТИ", "CAPACITY"); font.pixelSize: 11 }
                    }
                }
                Meta {
                    width: 180
                    horizontalAlignment: Text.AlignHCenter
                    text: page.ready ? page.grp(page.health.fullMah) + Ui.Lang.t(" из ", " of ") + page.grp(page.health.designMah) + Ui.Lang.t(" мА·ч по паспорту", " mAh by design") : ""
                }
            }
            Column {
                id: kv
                width: col.width - 206
                Repeater {
                    model: page.ready ? [
                        [Ui.Lang.t("Ёмкость", "Capacity"), page.grp(page.health.fullMah) + Ui.Lang.t(" мА·ч", " mAh")],
                        [Ui.Lang.t("Циклы", "Cycles"), String(page.health.cycles)],
                        [Ui.Lang.t("Сопротивление", "Resistance"), page.health.resistanceMohm + Ui.Lang.t(" мОм", " mΩ")],
                        [Ui.Lang.t("Напряжение покоя", "Resting voltage"), Ui.Lang.num(page.health.ocvMv / 1000, 2) + Ui.Lang.t(" В", " V")],
                        [Ui.Lang.t("Теплее 30 °C, 90 %+", "Above 30 °C, 90%+"), page.swell(30)],
                        [Ui.Lang.t("Теплее 35 °C, 90 %+", "Above 35 °C, 90%+"), page.swell(35)],
                        [Ui.Lang.t("Теплее 40 °C, 95 %+", "Above 40 °C, 95%+"), page.swell(40)],
                        [Ui.Lang.t("Последний 100 %", "Last at 100%"), page.lastFull > 0 ? page.day(page.lastFull) : Ui.Lang.t("не видела", "not seen")],
                        [Ui.Lang.t("Калибровка", "Calibration"), page.health.nextCalibration > 0 ? page.day(page.health.nextCalibration) : Ui.Lang.t("не нужна", "not needed")]] : []
                    delegate: Item {
                        required property var modelData
                        required property int index
                        width: kv.width
                        height: 28
                        Line { visible: index > 0; width: parent.width }
                        Label { height: parent.height; verticalAlignment: Text.AlignVCenter; text: modelData[0].toUpperCase() }
                        Text {
                            anchors.right: parent.right
                            height: parent.height
                            verticalAlignment: Text.AlignVCenter
                            text: modelData[1]
                            font.family: DeskStyle.mono
                            font.pixelSize: 13
                            color: DeskStyle.text
                        }
                    }
                }
            }
        }
        Column {
            width: col.width
            spacing: 12
            SubPlate { width: col.width; text: Ui.Lang.t("Неделя", "Week") }
            Row {
                spacing: 26
                BatteryChart { history: page.history }
                Meta {
                    width: col.width - 316 - 26
                    text: Ui.Lang.t("заряд и мощность за неделю — как в окне батареи на панели. «Теплее 35 °C, 90 %+» — счётчик самой батареи "
                                    + "в её памяти: сколько она провела тёплой и почти полной, на зарядке и без; это и есть путь к вздутию. Только растёт",
                                    "charge and power over the week — as in the battery window on the panel. “Above 35 °C, 90%+” is the battery's "
                                    + "own counter in its memory: how long it has been warm and nearly full, charging or not; that is the road to swelling. It only grows")
                          + (page.health.since > 0 ? Ui.Lang.t(". Эту батарею служба видит с ", ". The service has seen this battery since ") + page.day(page.health.since) : "")
                }
            }
        }
    }
}
