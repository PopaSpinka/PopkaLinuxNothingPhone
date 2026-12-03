// «Настройки» → Bluetooth: включить, мои устройства, устройства рядом, спарить и подключить, отключить,
// забыть. Данные и действия — служба naomid (naomiPhone.bluetooth, docs/NAOMID.md). Пока страница на
// экране, она раз в 25 с просит службу искать устройства (поиск идёт 30 с после последней просьбы).
// Касание: подключённое — действия; своё — подключить; чужое — спарить и подключить. Долгое нажатие на
// своё — действия. Код спаривания (телефон, компьютер) — в листе снизу: совпадает ли он с кодом на
// устройстве. Наушники и колонки спариваются без кода.
import QtQuick
import Naomi.Ui

Item {
    id: root
    property bool active                // страница на экране
    property bool inUse                 // раздел открыт или открывается / закрывается (строки списка держатся)
    signal backRequested()

    readonly property var bt: naomiPhone.bluetooth
    readonly property var mine: bt.devices.filter(d => d.paired)
    readonly property var nearby: bt.devices.filter(d => !d.paired)
    property string sheetAddress: ""
    property string sheetName: ""
    property string sheetMode: ""       // "" — листа нет; actions; confirm (сверить код); display (ввести код)
    property string sheetCode: ""
    readonly property var sheetDev: bt.devices.find(d => d.address === sheetAddress) ?? ({})
    property string note: ""
    property string noteName: ""

    function back() {
        if (sheetMode === "")
            return false
        if (sheetMode === "confirm")
            bt.call("ConfirmPairing", [false])
        sheetMode = ""
        return true
    }
    function openSheet(d, mode) {
        sheetAddress = d.address
        sheetName = d.name
        sheetMode = mode
    }
    function tap(d) {
        if (d.busy)
            return
        if (d.connected) {
            openSheet(d, "actions")
        } else {
            note = ""
            bt.call("Connect", [d.address])
        }
    }
    function hold(d) {
        if (d.paired)
            openSheet(d, "actions")
    }
    function failText(reason) {
        return ({ pairing: Lang.t("не спарилось", "pairing failed"), connect: Lang.t("не подключилось", "connection failed"), notfound: Lang.t("нет рядом", "not nearby"),
                  error: Lang.t("не вышло", "failed") })[reason] ?? reason
    }

    Timer {
        interval: 25000
        repeat: true
        triggeredOnStart: true
        running: root.active && naomiPower.displayOn && root.bt.powered
        onTriggered: root.bt.call("Scan")
    }
    Connections {
        target: root.bt
        function onBusSignal(name, args) {
            if (name === "Failed") {
                const d = root.bt.devices.find(x => x.address === args[0])
                root.noteName = d ? d.name : args[0]
                root.note = root.failText(args[1])
                if (root.sheetMode === "confirm" || root.sheetMode === "display")
                    root.sheetMode = ""
            } else if (name === "Pairing") {
                if (args[3] === "cancel") {
                    if (root.sheetMode === "confirm" || root.sheetMode === "display")
                        root.sheetMode = ""
                    return
                }
                root.sheetAddress = args[0]
                root.sheetName = args[1]
                root.sheetCode = args[2]
                root.sheetMode = args[3]
            }
        }
    }
    onActiveChanged: if (!active && sheetMode !== "") back()

    Rectangle { anchors.fill: parent; color: Theme.canvas }

    // строка устройства (Component, а не inline component: строке нужен id root этой страницы)
    Component {
        id: deviceRow
        Item {
            id: row
            required property var modelData
            width: parent ? parent.width : 0
            height: 58
            Rectangle { width: parent.width; height: 1; color: Theme.surfaceHigh }
            readonly property string kind: Theme.deviceKind(modelData.icon)
            Text {
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - status.width - 12
                elide: Text.ElideRight
                text: row.modelData.name
                font.family: Theme.soft
                font.variableAxes: Theme.softAxes
                font.pixelSize: 19
                color: row.modelData.connected ? Theme.amber : Theme.text
            }
            Caps {
                id: status
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                font.pixelSize: 11
                text: row.modelData.busy ? (row.modelData.connected ? Lang.t("отключаю", "disconnecting") : row.modelData.paired ? Lang.t("подключаю", "connecting") : Lang.t("спариваю", "pairing"))
                    : row.modelData.connected ? Lang.t("подключено", "connected") : row.kind
                color: row.modelData.connected || row.modelData.busy ? Theme.amber : Theme.dim
            }
            TapHandler {
                onTapped: root.tap(row.modelData)
                onLongPressed: root.hold(row.modelData)
            }
        }
    }

    SetHead {
        id: head
        x: Theme.pageMargin
        y: Theme.statusBarHeight + Theme.headTop
        width: root.width - 2 * Theme.pageMargin
        back: Lang.t("сеть", "network")
        title: "Bluetooth"
        note: root.note !== "" ? root.noteName + " · " + root.note
              : !root.bt.powered ? Lang.t("выключен", "off") : root.mine.some(d => d.connected) ? root.mine.find(d => d.connected).name : Lang.t("включён", "on")
        noteColor: root.note !== "" ? Theme.bad : Theme.muted
        onBackRequested: root.backRequested()
    }
    // Выключатель и списки прижаты к низу; страница стоит, прокручиваются только списки, когда не помещаются
    Item {
        id: block
        readonly property real room: root.height - (head.y + head.height + 20) - 34
        x: Theme.pageMargin
        width: root.width - 2 * Theme.pageMargin
        height: Math.min(room, power.height + (root.bt.powered ? lists.height : 0))
        y: root.height - 34 - height
        SetSwitchRow {
            id: power
            title: "Bluetooth"
            sub: !root.bt.powered ? Lang.t("выключен", "off") : root.bt.discovering ? Lang.t("ищу устройства…", "searching…") : Lang.t("включён", "on")
            on: root.bt.powered
            onToggled: root.bt.call("SetPowered", [!root.bt.powered])
        }
        Scroll {
            y: power.height
            width: parent.width
            height: parent.height - power.height
            clip: true
            contentHeight: lists.height
            Column {
                id: lists
                width: parent.width
                visible: root.bt.powered
                Item {
                    visible: root.mine.length > 0
                    width: parent.width; height: 40
                    Rectangle { width: parent.width; height: 1; color: Theme.surfaceHigh }
                    Caps { anchors.bottom: parent.bottom; anchors.bottomMargin: 6; text: Lang.t("мои устройства", "my devices"); font.pixelSize: 11 }
                }
                // строки держатся и при закрытом разделе: сборка списка при открытии давала заминку (docs/SMOOTH.md)
                Repeater { model: root.mine; delegate: deviceRow }
                Item {
                    width: parent.width; height: 40
                    Rectangle { width: parent.width; height: 1; color: Theme.surfaceHigh }
                    Caps {
                        anchors.bottom: parent.bottom; anchors.bottomMargin: 6
                        text: root.nearby.length > 0 ? Lang.t("рядом", "nearby") : root.bt.discovering ? Lang.t("ищу устройства…", "searching…") : Lang.t("рядом никого", "nothing nearby")
                        font.pixelSize: 11
                    }
                }
                Repeater { model: root.nearby; delegate: deviceRow }
            }
        }
    }

    // лист снизу: действия с устройством или код спаривания
    Rectangle {
        id: sheet
        visible: root.sheetMode !== ""
        width: parent.width
        height: sheetBody.height + 20 + 40 + 20
        y: parent.height - height + 20
        color: Theme.surface
        radius: 28
        MouseArea { anchors.fill: parent }   // касания листа не уходят в список под ним

        Column {
            id: sheetBody
            x: Theme.pageMargin + 8
            y: 20
            width: parent.width - 2 * (Theme.pageMargin + 8)
            spacing: 14
            Text {
                width: parent.width
                elide: Text.ElideRight
                text: (root.sheetMode === "confirm" || root.sheetMode === "display" ? Lang.t("спаривание · ", "pairing · ") : "")
                      + root.sheetName
                color: Theme.text
                font.family: Theme.soft
                font.variableAxes: Theme.softAxes
                font.pixelSize: 20
                font.weight: Font.Medium
            }
            Text {   // код спаривания крупно: 123 456
                visible: root.sheetMode === "confirm" || root.sheetMode === "display"
                text: root.sheetCode.length === 6 ? root.sheetCode.slice(0, 3) + " " + root.sheetCode.slice(3)
                                                  : root.sheetCode
                font.family: Theme.mono
                font.pixelSize: 34
                font.letterSpacing: 4
                color: Theme.text
            }
            Caps {
                visible: root.sheetMode === "confirm" || root.sheetMode === "display"
                width: parent.width
                wrapMode: Text.WordWrap
                text: root.sheetMode === "confirm" ? Lang.t("такой же код на устройстве?", "same code on the device?") : Lang.t("введите этот код на устройстве", "enter this code on the device")
                font.pixelSize: 12
            }
            Row {
                spacing: 8
                // код
                SetButton {
                    visible: root.sheetMode === "confirm"
                    text: Lang.t("нет", "no")
                    onClicked: { root.bt.call("ConfirmPairing", [false]); root.sheetMode = "" }
                }
                SetButton {
                    visible: root.sheetMode === "confirm"
                    text: Lang.t("да, совпадает", "yes, it matches")
                    accent: true
                    onClicked: { root.bt.call("ConfirmPairing", [true]); root.sheetMode = "" }
                }
                SetButton {
                    visible: root.sheetMode === "display"
                    text: Lang.t("скрыть", "hide")
                    onClicked: root.sheetMode = ""
                }
                // действия
                SetButton {
                    visible: root.sheetMode === "actions"
                    text: Lang.t("отмена", "cancel")
                    onClicked: root.sheetMode = ""
                }
                SetButton {
                    visible: root.sheetMode === "actions" && !root.sheetDev.connected
                    text: Lang.t("подключить", "connect")
                    accent: true
                    onClicked: { root.bt.call("Connect", [root.sheetAddress]); root.sheetMode = "" }
                }
                SetButton {
                    visible: root.sheetMode === "actions" && root.sheetDev.connected === true
                    text: Lang.t("отключить", "disconnect")
                    onClicked: { root.bt.call("Disconnect", [root.sheetAddress]); root.sheetMode = "" }
                }
                SetButton {
                    visible: root.sheetMode === "actions" && root.sheetDev.paired === true
                    text: Lang.t("забыть", "forget")
                    onClicked: { root.bt.call("Forget", [root.sheetAddress]); root.sheetMode = "" }
                }
            }
        }
    }
}
