import QtQuick
import Naomi.Ui

SetPage {
    id: page
    property bool testActive: false
    readonly property var glyph: naomiPhone.glyph
    readonly property bool ready: naomiPhone.available && glyph.available
    readonly property bool recordingReady: ready && glyph.recordingAvailable
    property bool writeFailed: false
    property bool recordingFailed: false
    property int revision: 0
    property int recordingRevision: 0
    property int selectedSegment: 3
    property int expanded: -1         // нижняя полоса
    property bool recordingOn: false
    property int recordingLevel: 70
    // 86 передаёт PWM 1295 из 3840, в пределах штатных 1306 для белого корпуса.
    readonly property int recordingLimit: 86
    // Порядок совпадает с кадровым интерфейсом драйвера. Индекс 4 — нижний сегмент.
    property var levels: [70, 70, 55, 40, 70, 70, 70, 70, 70, 70, 70, 70]
    property var switches: Array(12).fill(false)
    readonly property var light: levels.map((level, index) => switches[index] ? level : 0)
    readonly property var stripSwitches: switches.slice(4)
    readonly property var stripLevels: levels.slice(4)
    readonly property int stripOn: stripSwitches.filter(on => on).length
    readonly property int stripLit: light.slice(4).filter(level => level > 0).length
    readonly property bool uniformStrip: stripLevels.every(level => level === stripLevels[0])
    readonly property int stripMean: Math.round(stripLevels.reduce((sum, level) => sum + level, 0) / 8)
    readonly property var zones: [
        { id: 0, title: Lang.t("Вокруг камер", "Around cameras"), icon: "photo_camera" },
        { id: 1, title: Lang.t("Верхний штрих", "Upper diagonal"), icon: "show_chart" },
        { id: 12, title: Lang.t("Красная точка", "Red recording light"), icon: "fiber_manual_record" },
        { id: 2, title: Lang.t("Кольцо", "Ring"), icon: "circle" },
        { id: -1, title: Lang.t("Нижняя полоса", "Lower strip"), icon: "more_vert" },
        { id: 3, title: Lang.t("Нижняя точка", "Lower dot"), icon: "fiber_manual_record" }
    ]

    title: Lang.t("Глифы", "Glyphs")
    note: !ready ? Lang.t("Нужно ядро с раздельным управлением", "Kernel with individual Glyph control required")
                 : writeFailed || recordingFailed ? Lang.t("Не удалось обновить подсветку", "Could not update the lights") : "Nothing Phone (1)"
    noteColor: writeFailed || recordingFailed ? Theme.bad : Theme.muted

    function pct(level) { return level + "%" }
    function submit() {
        if (!ready || !testActive)
            return
        const current = ++revision
        const frame = light.map(level => String(Math.round(level * 255 / 100)))
        glyph.call("SetFrame", [frame], ok => {
            if (current === revision)
                writeFailed = !ok
        })
    }
    function submitRecording() {
        if (!recordingReady || !testActive)
            return
        const current = ++recordingRevision
        const level = recordingOn ? Math.round(recordingLevel * recordingLimit / 100) : 0
        glyph.call("SetRecording", [level], ok => {
            if (current === recordingRevision)
                recordingFailed = !ok
        })
    }
    function clearLights() {
        sendLater.stop()
        sendRecordingLater.stop()
        ++revision
        ++recordingRevision
        switches = Array(12).fill(false)
        recordingOn = false
        if (ready)
            glyph.call("SetFrame", [Array(12).fill("0")])
        if (recordingReady)
            glyph.call("SetRecording", [0])
        writeFailed = false
        recordingFailed = false
    }
    function toggle(index) {
        if (!testActive || !ready)
            return
        if (index === 12) {
            if (!recordingReady)
                return
            recordingOn = !recordingOn
            sendRecordingLater.stop()
            submitRecording()
            return
        }
        const next = switches.slice()
        if (index < 0)
            next.fill(stripOn !== 8, 4)
        else
            next[index] = !next[index]
        switches = next
        sendLater.stop()
        submit()
    }
    function adjust(index, value) {
        if (!testActive || !ready)
            return
        const level = Math.round(value * 100)
        if (index === 12) {
            if (!recordingReady)
                return
            recordingLevel = level
            if (!sendRecordingLater.running)
                sendRecordingLater.start()
            return
        }
        const next = levels.slice()
        if (index < 0)
            next.fill(level, 4)
        else
            next[index] = level
        levels = next
        if (!sendLater.running)
            sendLater.start()
    }
    onTestActiveChanged: {
        if (!testActive)
            clearLights()
    }
    onReadyChanged: {
        if (!ready)
            clearLights()
    }

    Timer {
        id: sendLater
        interval: 70
        onTriggered: page.submit()
    }
    Timer {
        id: sendRecordingLater
        interval: 70
        onTriggered: page.submitRecording()
    }

    SetHeroPhone {
        x: -Theme.pageMargin
        width: page.width
        manualGlyph: page.light
        recordingLevel: page.recordingOn ? page.recordingLevel : 0
    }

    Repeater {
        model: page.zones
        delegate: Column {
            id: zone
            required property var modelData
            readonly property int channel: modelData.id
            readonly property bool strip: channel < 0
            readonly property bool recording: channel === 12
            readonly property bool supported: recording ? page.recordingReady : page.ready
            readonly property bool open: page.expanded === channel
            readonly property bool on: recording ? page.recordingOn : strip ? page.stripOn === 8 : page.switches[channel]
            readonly property int level: recording ? page.recordingLevel : strip ? page.stripMean : page.levels[channel]
            readonly property bool lit: strip ? page.stripLit > 0 : on && level > 0
            width: parent.width
            Item {
                id: row
                width: parent.width
                height: 56
                Rectangle { width: parent.width; height: 1; color: Theme.surfaceHigh }
                Item {
                    width: parent.width - 66
                    height: parent.height
                    SetIcon {
                        id: zoneIcon
                        anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        name: zone.modelData.icon
                        color: zone.lit ? (zone.recording ? Theme.bad : Theme.amber) : Theme.muted
                        size: 20
                    }
                    Text {
                        anchors.left: zoneIcon.right
                        anchors.leftMargin: 11
                        anchors.right: stateText.left
                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        font.family: Theme.soft
                        font.variableAxes: Theme.softAxes
                        font.pixelSize: 17
                        color: Theme.text
                        text: zone.modelData.title
                        elide: Text.ElideRight
                    }
                    Text {
                        id: stateText
                        anchors.right: chevron.left
                        anchors.rightMargin: 7
                        anchors.verticalCenter: parent.verticalCenter
                        text: zone.recording && !zone.supported ? Lang.t("нужно ядро", "kernel needed") : zone.strip
                              ? (page.stripLit ? page.stripLit + Lang.t(" из 8", " of 8") : Lang.t("выкл.", "off"))
                              : (zone.on ? page.pct(zone.level) : Lang.t("выкл.", "off"))
                        color: zone.lit ? (zone.recording ? Theme.bad : Theme.amber) : Theme.muted
                        font.family: Theme.soft
                        font.variableAxes: Theme.softAxes
                        font.pixelSize: 12
                    }
                    SetIcon {
                        id: chevron
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        name: zone.open ? "expand_more" : "chevron_right"
                        color: Theme.dim
                        size: 16
                    }
                    TapHandler {
                        onTapped: page.expanded = zone.open ? -2 : zone.channel
                    }
                }
                SetSwitch {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    on: zone.on
                    mixed: zone.strip && page.stripOn > 0 && page.stripOn < 8
                    enabled: zone.supported && page.testActive
                    opacity: enabled ? 1 : 0.45
                    onToggled: page.toggle(zone.channel)
                    Accessible.role: Accessible.CheckBox
                    Accessible.name: zone.modelData.title
                    Accessible.checked: on
                }
            }
            Column {
                width: parent.width
                visible: zone.open
                spacing: 6
                SetFat {
                    height: 46
                    enabled: zone.supported && page.testActive
                    opacity: enabled ? 1 : 0.45
                    icon: "light_mode"
                    label: zone.strip ? Lang.t("Яркость всех сегментов", "All segment brightness") : Lang.t("Яркость", "Brightness")
                    note: zone.strip && !page.uniformStrip ? Lang.t("разная", "mixed") : page.pct(zone.level)
                    value: zone.level / 100
                    onMoved: v => page.adjust(zone.channel, v)
                }
                Column {
                    width: parent.width
                    visible: zone.strip
                    spacing: 5
                    Item {
                        width: parent.width
                        height: 20
                        Text {
                            anchors.left: parent.left
                            anchors.verticalCenter: parent.verticalCenter
                            color: Theme.muted
                            font.family: Theme.soft
                            font.pixelSize: 12
                            text: Lang.t("Сегменты", "Segments")
                        }
                        Text {
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            color: Theme.muted
                            font.family: Theme.soft
                            font.pixelSize: 12
                            text: Lang.t("Снизу вверх", "Bottom to top")
                        }
                    }
                    Grid {
                        id: keys
                        width: parent.width
                        columns: width >= 360 ? 8 : 4
                        spacing: 4
                        Repeater {
                            model: 8
                            Rectangle {
                                id: key
                                required property int index
                                readonly property bool selected: page.selectedSegment === index
                                readonly property bool lit: page.light[index + 4] > 0
                                width: Math.floor((keys.width - (keys.columns - 1) * keys.spacing) / keys.columns)
                                height: 46
                                radius: 10
                                color: selected ? Theme.amberFaint : Theme.surface
                                border.width: selected ? 1 : 0
                                border.color: Theme.amber
                                Column {
                                    anchors.centerIn: parent
                                    spacing: 3
                                    Rectangle {
                                        anchors.horizontalCenter: parent.horizontalCenter
                                        width: 11; height: 3; radius: 1.5
                                        color: key.lit ? Theme.text : Theme.dim
                                    }
                                    Text {
                                        anchors.horizontalCenter: parent.horizontalCenter
                                        text: key.index + 1
                                        color: key.selected ? Theme.amber : key.lit ? Theme.text : Theme.muted
                                        font.family: Theme.soft
                                        font.pixelSize: 14
                                    }
                                }
                                TapHandler { onTapped: page.selectedSegment = key.index }
                            }
                        }
                    }
                    Item {
                        width: parent.width
                        height: 44
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: Lang.t("Сегмент ", "Segment ") + (page.selectedSegment + 1)
                            color: Theme.text
                            font.family: Theme.soft
                            font.pixelSize: 15
                        }
                        SetSwitch {
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            on: page.switches[page.selectedSegment + 4]
                            enabled: page.ready && page.testActive
                            opacity: enabled ? 1 : 0.45
                            onToggled: page.toggle(page.selectedSegment + 4)
                        }
                    }
                    SetFat {
                        height: 46
                        enabled: page.ready && page.testActive
                        opacity: enabled ? 1 : 0.45
                        icon: "light_mode"
                        label: Lang.t("Яркость сегмента", "Segment brightness")
                        note: page.pct(page.levels[page.selectedSegment + 4])
                        value: page.levels[page.selectedSegment + 4] / 100
                        onMoved: v => page.adjust(page.selectedSegment + 4, v)
                    }
                }
                Item { width: 1; height: 6 }
            }
        }
    }
}
