// «Настройки» → «Батарея» (выбор пользователя 21 ноября 2026 — вариант 08 «Заряд и тепло» из десяти макетов): слева два
// столбика — заряд с коридором режима (жёлтым: от «снова ниже» до «заряжать до») и температура батареи с порогами
// 35 · 40 · 45 °C; справа — что сейчас, режимы плиткой 2 × 2 («Каждый день» 75–80 %, «Только док» 45–55 %, «Своё»,
// «Без предела»), уставки «Своего» и «до 100 % один раз»; ниже — защита: жара, запасная защита ядра, калибровка,
// выключение на 3 %. Ведёт naomid (объект Charge, docs/NAOMID.md «Заряд»); ток, напряжение и температура — Sample()
// батареи раз в 2 с, пока раздел виден.
import QtQuick
import Naomi.Ui as Ui
import QtQuick.Shapes
import ".."

Item {
    id: page
    property var sw
    readonly property var ch: naomiPhone.charge
    readonly property int level: naomiPhone.battery.percent
    property var sample: ({})
    readonly property bool known: sample.batteryC !== undefined
    readonly property real tempC: known ? sample.batteryC : 0
    readonly property bool plugged: ch.state !== "battery"
    readonly property var modes: [
        { id: "daily", name: Ui.Lang.t("Каждый день", "Daily"), up: 80, lo: 75, s: Ui.Lang.t("с собой", "on the go") },
        { id: "dock", name: Ui.Lang.t("Только док", "Dock only"), up: 55, lo: 45, s: Ui.Lang.t("всегда на доке", "always docked") },
        { id: "custom", name: Ui.Lang.t("Своё", "Custom"), up: ch.upper, lo: ch.lower, s: Ui.Lang.t("сами", "your own") },
        { id: "off", name: Ui.Lang.t("Без предела", "No limit"), up: 100, lo: 97, s: Ui.Lang.t("как было", "as before") }]
    readonly property var mode: modes.find(m => m.id === ch.mode) || modes[0]
    readonly property string pct: Ui.Lang.t(" %", "%")   // «80 %» / «80%»
    implicitHeight: col.height

    Timer {
        interval: 2000
        running: page.visible
        repeat: true
        triggeredOnStart: true
        onTriggered: naomiPhone.battery.call("Sample", [], s => page.sample = s)
    }

    function comma(v, d) { return Ui.Lang.num(v, d) }
    // напряжение покоя при заряде (батарея на 4,45 В): 100 % — замер, остальное — оценка (как у naomid, charge.cpp)
    function volts(p) {
        const t = [[0, 3.35], [10, 3.70], [20, 3.73], [30, 3.78], [40, 3.82], [50, 3.87], [60, 3.95], [70, 4.03],
                   [80, 4.12], [90, 4.27], [100, 4.41]]
        for (let i = 1; i < t.length; ++i)
            if (p <= t[i][0])
                return comma(t[i - 1][1] + (t[i][1] - t[i - 1][1]) * (p - t[i - 1][0]) / 10, 2)
        return comma(4.41, 2)
    }
    function day(t) { return Ui.Lang.day(t) }
    function band(m) { return m.up >= 100 ? Ui.Lang.t("до 100 %", "to 100%") : m.lo + "–" + m.up + pct }

    // что сейчас: слово (светлым) и пояснение
    readonly property var now: {
        const m = mode.name.toLowerCase()
        switch (ch.state) {
        case "charging": return [Ui.Lang.t("заряжается до ", "charging to ") + ch.stop + pct,
                                 Ui.Lang.t("дойдёт — заряд встанет, а телефон так и будет питаться от кабеля", "once there, charging stops and the phone keeps running off the cable")]
        case "holding": return [Ui.Lang.t("держит ", "holding ") + level + pct,
                                level >= 100 ? Ui.Lang.t("полная: дозаряд с 97 % — на кабеле батарея стоит на 4,41 В", "full: tops up from 97% — on cable the battery sits at 4.41 V")
                                             : Ui.Lang.t("батарея отдыхает: телефон питается от кабеля", "battery resting: the phone runs off the cable")]
        case "short": return [Ui.Lang.t("кабель не тянет", "cable is too weak"),
                              Ui.Lang.t("на кабеле, а заряд уходит: телефон тратит больше, чем даёт кабель", "on cable, yet draining: the phone uses more than the cable gives")]
        case "draining": return [Ui.Lang.t("спускается к ", "draining to ") + ch.stop + pct, ch.warm
            ? Ui.Lang.t("полчаса теплее 35 °C — верх снижен до 60 %; питание от кабеля отключено, пока батарея не спустится", "half an hour above 35 °C — top lowered to 60%; cable power is cut until the battery drains down")
            : Ui.Lang.t("питание от кабеля отключено, пока батарея не дойдёт до верха: так быстрее уходит с высокого напряжения", "cable power is cut until the battery drains to the top limit: it leaves high voltage sooner")]
        case "hot": return [Ui.Lang.t("пауза: жарко", "paused: hot"), Ui.Lang.t("батарея ", "battery ") + comma(tempC, 1)
                            + Ui.Lang.t(" °C — заряд продолжится, когда остынет до 37 °C", " °C — charging resumes once it cools to 37 °C")]
        case "full": return [Ui.Lang.t("до 100 % один раз", "to 100% once"), Ui.Lang.t("отключите кабель — и снова «", "unplug the cable — and back to “") + m
                             + Ui.Lang.t("»; на 100 % — не дольше 3 ч", "”; at 100% — no longer than 3 h")]
        case "calibrating": return [Ui.Lang.t("калибровка", "calibration"), ch.stop <= 15
            ? Ui.Lang.t("спускается до 15 %, потом одним заходом до 100 % — чтобы проценты не врали", "draining to 15%, then to 100% in one go — so the percent stays honest")
            : Ui.Lang.t("одним заходом до 100 %, полчаса — и назад к режиму", "to 100% in one go, half an hour — then back to the mode")]
        case "learning": return [Ui.Lang.t("новая батарея", "new battery"), Ui.Lang.t("первый заряд до 100 % — датчик учит её ёмкость", "first charge to 100% — the gauge learns its capacity")]
        default: return [Ui.Lang.t("от батареи", "on battery"), Ui.Lang.t("на кабеле — ", "on cable — ")
                         + (level < mode.up ? Ui.Lang.t("заряд до ", "charge to ") + mode.up + pct : Ui.Lang.t("не раньше ", "no charging until ") + mode.lo + pct)]
        }
    }
    readonly property string modeNote: {
        switch (ch.mode) {
        case "dock": return Ui.Lang.t("держит 45–55 % (≈ ", "holds 45–55% (≈ ") + volts(45) + "–" + volts(55)
                            + Ui.Lang.t(" В) — ниже ступеньки старения около 60 %: телефон питается от кабеля, батарея отдыхает", " V) — below the aging step near 60%: the phone runs off the cable, the battery rests")
        case "custom": return Ui.Lang.t("заряжать до ", "charge to ") + ch.upper + pct + " (≈ " + volts(ch.upper)
                              + Ui.Lang.t(" В), снова — ниже ", " V), again — below ") + ch.lower + pct
        case "off": return Ui.Lang.t("до 100 % (≈ 4,41 В) и дозаряд с 97 % — как было; на доке так батарея стареет быстрее всего", "to 100% (≈ 4.41 V) with top-ups from 97% — as before; on the dock this ages the battery fastest")
        default: return Ui.Lang.t("до 80 % (≈ ", "to 80% (≈ ") + volts(80)
                        + Ui.Lang.t(" В) — на день хватает; на кабеле снова заряжается ниже 75 %. Перед дорогой — «до 100 % один раз»", " V) — enough for a day; on cable it charges again below 75%. Before a trip — “to 100% once”")
        }
    }

    component Seg: NButton { height: 30 }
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
        color: DeskStyle.muted
    }
    component Line: Rectangle { height: 1; color: DeskStyle.amberA(DeskStyle.line) }
    component Big: Row {   // число под столбиком: тонко, единица мельче приглушённым
        id: big
        property string value
        property string unit
        property color tone: DeskStyle.text
        spacing: 4
        Text {
            id: num
            text: big.value
            font.family: DeskStyle.sans
            font.pixelSize: 30
            font.weight: Font.ExtraLight
            color: big.tone
        }
        Text {
            y: num.baselineOffset - baselineOffset
            text: big.unit
            font.family: DeskStyle.sans
            font.pixelSize: 14
            font.weight: Font.Light
            color: DeskStyle.muted
        }
    }
    component Dash: Row {   // пунктир порога поперёк столбика
        property color tone
        spacing: 3
        Repeater { model: 12; Rectangle { width: 4; height: 1; color: parent.tone } }
    }

    // столбик: корпус 64 × 220, внутри — заливка на долю fill (0…1) с зазором 4
    component Column64: Rectangle {
        property real fill: 0
        property color tone: DeskStyle.muted
        property real toneOpacity: 0.55
        width: 64; height: 220
        radius: 8
        color: Qt.rgba(1, 1, 1, 0.06)
        border.width: 1.5
        border.color: DeskStyle.muted
        Rectangle {
            x: 4; width: 56
            height: Math.max(0, 212 * Math.min(1, parent.fill))
            y: 4 + 212 - height
            radius: 4
            color: parent.tone
            opacity: parent.toneOpacity
            Behavior on height { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }
        }
    }

    Column {
        id: col
        width: page.width
        spacing: 22

        // ---------- 01 батарея ----------
        Column {
            width: col.width
            spacing: 16
            Head { width: col.width; num: "01"; title: Ui.Lang.t("БАТАРЕЯ", "BATTERY"); info: page.now[0] + " · " + page.mode.name.toLowerCase() }
            Row {
                spacing: 26
                Item {   // два столбика: заряд и тепло
                    width: 250
                    height: 286
                    Item {
                        width: 125; height: parent.height
                        Column64 {
                            id: charge
                            x: (parent.width - width) / 2
                            fill: page.level / 100
                            tone: page.ch.state === "hot" ? DeskStyle.bad : page.plugged ? DeskStyle.teal : DeskStyle.muted
                            toneOpacity: page.plugged ? 0.5 : 0.55
                            Item {   // коридор режима: от «снова ниже» до «заряжать до»
                                visible: page.mode.up < 100
                                x: -7; width: 78
                                y: 4 + 212 * (1 - page.mode.up / 100)
                                height: 212 * (page.mode.up - page.mode.lo) / 100
                                Rectangle { anchors.fill: parent; color: DeskStyle.amberA(0.12) }
                                Rectangle { width: parent.width; height: 1.5; color: DeskStyle.amber }
                                Rectangle { y: parent.height - 1.5; width: parent.width; height: 1.5; color: DeskStyle.amber }
                            }
                        }
                        Big { anchors.horizontalCenter: parent.horizontalCenter; y: 230; value: page.level; unit: "%" }
                        Label { anchors.horizontalCenter: parent.horizontalCenter; y: 270; text: Ui.Lang.t("ЗАРЯД", "CHARGE") }
                    }
                    Item {
                        x: 125
                        width: 125; height: parent.height
                        readonly property real t0: 20
                        readonly property real t1: 50
                        function yOf(t) { return 4 + 212 * (1 - (t - t0) / (t1 - t0)) }
                        Column64 {
                            id: temp
                            x: (parent.width - width) / 2
                            fill: page.known ? (page.tempC - parent.t0) / (parent.t1 - parent.t0) : 0
                            tone: page.tempC >= 40 ? DeskStyle.bad : DeskStyle.muted
                        }
                        Repeater {
                            model: [[35, DeskStyle.dim], [40, DeskStyle.amber], [45, DeskStyle.bad]]
                            delegate: Item {
                                required property var modelData
                                y: parent.yOf(modelData[0])
                                Dash { x: temp.x - 10; tone: modelData[1] }
                                Text {
                                    x: temp.x + temp.width + 8; y: -7
                                    text: modelData[0] + "°"
                                    font.family: DeskStyle.mono
                                    font.pixelSize: 11
                                    color: modelData[0] === 35 ? DeskStyle.dim : modelData[1]
                                }
                            }
                        }
                        Big {
                            anchors.horizontalCenter: temp.horizontalCenter
                            y: 230
                            value: page.known ? page.comma(page.tempC, 1) : "…"
                            unit: "°C"
                            tone: page.tempC >= 40 ? DeskStyle.bad : DeskStyle.text
                        }
                        Label { anchors.horizontalCenter: temp.horizontalCenter; y: 270; text: Ui.Lang.t("БАТАРЕЯ", "BATTERY") }
                    }
                }
                Column {
                    id: rcol
                    width: col.width - 276
                    spacing: 12
                    Meta {
                        width: rcol.width
                        textFormat: Text.StyledText
                        text: "<font color='" + DeskStyle.text + "'>" + page.now[0] + "</font> · " + page.now[1]
                    }
                    Meta {
                        width: rcol.width
                        color: DeskStyle.dim
                        text: Ui.Lang.t("тепло: 35 °C полчаса — верх 60 % · 40 °C — пауза заряда · 42–55 °C — ядро само убавляет ток, выше 55 °C — стоп", "heat: 35 °C for half an hour — top 60% · 40 °C — charging pauses · 42–55 °C — the kernel lowers the current itself, above 55 °C — stop")
                    }
                    Grid {
                        columns: 2
                        spacing: 7
                        Repeater {
                            model: page.modes
                            delegate: Item {
                                id: tile
                                required property var modelData
                                readonly property bool on: page.ch.mode === modelData.id
                                readonly property real dy: tileArea.pressed ? 1 : 0
                                width: (rcol.width - 7) / 2
                                height: 48
                                Rectangle {
                                    y: tile.dy
                                    width: tile.width; height: tile.height
                                    color: tile.on ? DeskStyle.amberA(0.09) : tileArea.containsMouse ? DeskStyle.amberA(DeskStyle.itemHover) : "transparent"
                                    border.width: 1
                                    border.color: DeskStyle.amberA(DeskStyle.line)
                                }
                                Rectangle {
                                    y: tile.dy
                                    width: 3; height: tile.height
                                    color: tile.on ? DeskStyle.amber : Qt.rgba(125 / 255, 120 / 255, 110 / 255, 0.55)
                                }
                                Text {
                                    x: 14; y: 9 + tile.dy
                                    text: tile.modelData.name.toUpperCase()
                                    font.family: DeskStyle.mono
                                    font.pixelSize: 12
                                    font.weight: Font.Medium
                                    font.letterSpacing: 12 * 0.14
                                    color: tile.on ? DeskStyle.amber : DeskStyle.muted
                                }
                                Text {
                                    x: 14; y: 27 + tile.dy
                                    width: tile.width - 20
                                    elide: Text.ElideRight
                                    text: page.band(tile.modelData) + " · " + tile.modelData.s
                                    font.family: DeskStyle.mono
                                    font.pixelSize: 12
                                    color: DeskStyle.dim
                                }
                                MouseArea {
                                    id: tileArea
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    onClicked: page.ch.call("SetMode", [tile.modelData.id])
                                }
                            }
                        }
                    }
                    Column {   // уставки «Своего»
                        visible: page.ch.mode === "custom"
                        width: rcol.width
                        Repeater {
                            model: [[Ui.Lang.t("Заряжать до", "Charge to"), "upper"], [Ui.Lang.t("Снова ниже", "Resume below"), "lower"]]
                            delegate: Item {
                                required property var modelData
                                required property int index
                                width: rcol.width
                                height: 40
                                Line { visible: index > 0; width: parent.width }
                                Label { height: parent.height; verticalAlignment: Text.AlignVCenter; text: modelData[0].toUpperCase() }
                                Stepper {
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    readonly property bool up: modelData[1] === "upper"
                                    value: up ? page.ch.upper : page.ch.lower
                                    from: up ? 50 : 20
                                    to: up ? 100 : page.ch.upper - 5
                                    step: 5
                                    unit: "%"
                                    onMoved: (v) => page.ch.call("SetLimits", up ? [v, Math.min(page.ch.lower, v - 5)] : [page.ch.upper, v])
                                }
                            }
                        }
                    }
                    Seg {
                        width: rcol.width
                        tone: page.ch.fullOnce ? "goOn" : "go"
                        text: page.ch.fullOnce ? Ui.Lang.t("До 100 % · отменить", "To 100% · cancel") : Ui.Lang.t("До 100 % один раз", "To 100% once")
                        onClicked: page.ch.call("ChargeFull", [!page.ch.fullOnce])
                    }
                    Meta { width: rcol.width; text: page.modeNote }
                }
            }
        }

        // ---------- 02 защита ----------
        Column {
            width: col.width
            spacing: 6
            Head { width: col.width; num: "02"; title: Ui.Lang.t("ЗАЩИТА", "PROTECTION") }
            Repeater {
                model: [
                    ["heat", Ui.Lang.t("Жара", "Heat"), Ui.Lang.t("на кабеле теплее 35 °C полчаса — верх 60 %; теплее 40 °C — заряд на паузе, пока не остынет до 37 °C", "on cable above 35 °C for half an hour — top 60%; above 40 °C — charging pauses until it cools to 37 °C")],
                    ["defender", Ui.Lang.t("Защита ядра Google", "Google kernel defender"), Ui.Lang.t("запасная, когда предела нет («Без предела», «до 100 % один раз»): 6 ч на кабеле в тепле — спустить до 80 %. С завода стоит «вхолостую», даже в Android", "a backup for when there is no limit (“No limit”, “to 100% once”): 6 h on cable in the warmth — drain to 80%. From the factory it is set to “dry run”, even on Android")],
                    ["calibrate", Ui.Lang.t("Калибровка процентов", "Percent calibration"), Ui.Lang.t("раз в месяц, в прохладе: от 15 % одним заходом до 100 %, полчаса — и назад к режиму", "once a month, when cool: from 15% to 100% in one go, half an hour — then back to the mode")
                        + (page.ch.nextCalibration > 0 ? Ui.Lang.t(" · следующая — ", " · next — ") + page.day(page.ch.nextCalibration) : "")
                        + (page.ch.lastFull > 0 ? Ui.Lang.t(" · последний 100 %: ", " · last 100%: ") + page.day(page.ch.lastFull) : "")],
                    ["lowoff", Ui.Lang.t("Выключить на 3 %", "Power off at 3%"), Ui.Lang.t("без кабеля на 3 % — аккуратно выключить телефон: лежать в нуле батарее вредно", "at 3% off the cable — power the phone off cleanly: sitting at zero harms the battery")]]
                delegate: Item {
                    id: prow
                    required property var modelData
                    required property int index
                    readonly property string key: modelData[0]
                    readonly property bool on: key === "heat" ? page.ch.heat : key === "defender" ? page.ch.defender
                                             : key === "calibrate" ? page.ch.calibrate : page.ch.lowOff
                    width: col.width
                    height: desc.y + desc.height + 12
                    Line { visible: prow.index > 0; width: parent.width }
                    Label { y: 12; text: prow.modelData[1].toUpperCase() }
                    Meta {
                        id: desc
                        y: 31
                        width: prow.width - 160
                        color: DeskStyle.dim
                        text: prow.modelData[2]
                    }
                    Row {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 6
                        Seg { width: 64; text: Ui.Lang.t("Выкл", "Off"); tone: prow.on ? "off" : "on"; onClicked: page.ch.call("SetOption", [prow.key, false]) }
                        Seg { width: 64; text: Ui.Lang.t("Вкл", "On"); tone: prow.on ? "on" : "off"; onClicked: page.ch.call("SetOption", [prow.key, true]) }
                    }
                }
            }
        }
    }
}
