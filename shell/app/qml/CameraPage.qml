// «Камера» (docs/CAMERA.md; просьба владельца 2 декабря 2026). Первый шаг: видоискатель и фото.
// Сверху вниз: строка состояния, кадр видоискателя 4:3 во всю ширину, внизу — последний снимок (касание открывает
// «Галерею»), круглая кнопка съёмки и смена камеры (если камер больше одной).
// Камера (naomiCamera, camera_device.h) включена, только пока страница открыта и экран горит: open.
// Кадр приходит таким, как его видит датчик — лёжа; поворачиваем здесь (rotation), у фронтальной — зеркалим,
// как в зеркале (сам снимок сохраняется незеркальным).
// Снимает и кнопка громкости (любая из двух): её ловит ShellView и зовёт shoot().
// Видео (просьба владельца 7 декабря 2026): над кнопкой — переключатель «Фото | Видео»; в режиме видео кнопка
// красная, касание начинает запись, второе — останавливает (кнопка громкости — так же). Пока идёт запись, вверху
// кадра — красная точка и время, камеру и режим сменить нельзя. Файл — в «Галерею». Звука в записи нет.
import QtQuick
import Naomi.Ui
import Naomi.Shell

Item {
    id: page
    property bool open: false
    signal openGallery()

    readonly property bool turned: naomiCamera.rotation % 180 !== 0
    readonly property size frame: naomiCamera.frameSize
    // кадр после поворота: ширина и высота
    readonly property real shotW: turned ? frame.height : frame.width
    readonly property real shotH: turned ? frame.width : frame.height
    readonly property real viewH: shotW > 0 ? Math.round(width * shotH / shotW) : Math.round(width * 4 / 3)

    onOpenChanged: naomiCamera.setActive(open)
    Component.onCompleted: naomiCamera.setActive(open)
    Component.onDestruction: naomiCamera.setActive(false)

    function backKind() { return "" }

    // снимок: кнопка на экране или кнопка громкости (ShellView, naomiPower.volumeKey)
    function shoot() {
        if (!naomiCamera.active || naomiCamera.shooting)
            return
        if (page.videoMode) {
            if (naomiCamera.recording) naomiCamera.stopRecording()
            else naomiCamera.startRecording()
            return
        }
        blinkAnim.restart()
        naomiCamera.shoot()
    }

    // ── видео ──
    property bool videoMode: false
    property double recStart: 0         // когда началась запись (мс)
    property int recSec: 0
    Connections {
        target: naomiCamera
        function onRecordingChanged() {
            if (naomiCamera.recording) { page.recStart = Date.now(); page.recSec = 0 }
        }
        function onVideoSaved(path) { naomiGallery.rescan() }
        function onVideoFailed() { failNote.show(Lang.t("Видео не записано", "Video was not saved")) }
    }
    Timer {
        interval: 250; repeat: true
        running: naomiCamera.recording
        onTriggered: page.recSec = Math.floor((Date.now() - page.recStart) / 1000)
    }
    function clock(s) {
        const m = Math.floor(s / 60), r = s % 60
        return (m < 10 ? "0" : "") + m + ":" + (r < 10 ? "0" : "") + r
    }

    Rectangle { anchors.fill: parent; color: "#000000" }

    // ── видоискатель ──
    Item {
        id: finder
        y: Theme.statusBarHeight + 34
        width: parent.width
        height: page.viewH
        clip: true

        CameraView {
            id: view
            camera: naomiCamera
            anchors.centerIn: parent
            width: page.turned ? finder.height : finder.width
            height: page.turned ? finder.width : finder.height
            rotation: naomiCamera.rotation
            transform: Scale {
                origin.x: view.width / 2; origin.y: view.height / 2
                // зеркало слева направо. Qt применяет этот список после поворота (rotation), уже в осях экрана
                // (проверено 2 декабря 2026: отражение по другой оси переворачивало картинку вверх ногами)
                xScale: naomiCamera.front ? -1 : 1
            }
            opacity: naomiCamera.active ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: 180 } }
        }

        // фокус касанием: точка экрана → точка кадра датчика (mapFromItem учитывает поворот и зеркало кадра);
        // объектив наводится туда и стоит, пока не коснутся снова. Смена камеры — снова сам, по центру.
        TapHandler {
            enabled: naomiCamera.canFocus && naomiCamera.active
            onTapped: (ev) => {
                const p = view.mapFromItem(finder, ev.position.x, ev.position.y)
                focusMark.x = ev.position.x - focusMark.width / 2
                focusMark.y = ev.position.y - focusMark.height / 2
                focusMark.shown = true
                focusMark.restart()
                naomiCamera.focusAt(p.x / view.width, p.y / view.height)
            }
        }

        // рамка фокуса: белая — ищет, цвета акцента — навёлся, красная — не на что наводить
        Rectangle {
            id: focusMark
            property bool shown: false
            readonly property string state_: naomiCamera.focusState
            width: 76; height: 76; radius: 10
            color: "transparent"
            border.width: 2
            border.color: state_ === "focused" ? Theme.amber : state_ === "failed" ? Theme.bad : Theme.text
            visible: shown && naomiCamera.focusLocked && naomiCamera.active
            opacity: 1
            scale: 1
            function restart() { markAnim.restart() }
            SequentialAnimation {
                id: markAnim
                ParallelAnimation {
                    NumberAnimation { target: focusMark; property: "scale"; from: 1.35; to: 1; duration: 200; easing.type: Easing.OutCubic }
                    NumberAnimation { target: focusMark; property: "opacity"; from: 0; to: 1; duration: 120 }
                }
            }
            // навёлся — рамка тускнеет, но остаётся: фокус стоит здесь
            states: State {
                when: focusMark.state_ === "focused" || focusMark.state_ === "failed"
                PropertyChanges { target: focusMark; opacity: 0.55 }
            }
            transitions: Transition { NumberAnimation { property: "opacity"; duration: 900; easing.type: Easing.InCubic } }
        }

        // затвор: кадр на миг гаснет
        Rectangle {
            id: blink
            anchors.fill: parent
            color: "#000000"
            opacity: 0
            SequentialAnimation {
                id: blinkAnim
                NumberAnimation { target: blink; property: "opacity"; to: 0.85; duration: 50 }
                NumberAnimation { target: blink; property: "opacity"; to: 0; duration: 180; easing.type: Easing.OutCubic }
            }
        }

        Spinner {
            anchors.centerIn: parent
            visible: naomiCamera.starting
        }

        // идёт запись: красная точка и время — вверху кадра
        Rectangle {
            visible: naomiCamera.recording
            anchors.horizontalCenter: parent.horizontalCenter
            y: 14
            width: recRow.width + 24; height: 32; radius: 16
            color: Qt.rgba(0, 0, 0, 0.5)
            Row {
                id: recRow
                anchors.centerIn: parent
                spacing: 8
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 10; height: 10; radius: 5
                    color: "#e5484d"
                }
                Text {
                    text: page.clock(page.recSec)
                    font.family: Theme.sans; font.pixelSize: 16; font.weight: Font.Medium
                    font.features: ({ "tnum": 1 })
                    color: Theme.text
                }
            }
        }

        Column {
            anchors.centerIn: parent
            width: parent.width - 2 * Theme.margin
            spacing: 8
            visible: naomiCamera.error !== ""
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "no_photography"
                font.family: "Material Symbols Rounded"; font.pixelSize: 44
                color: Theme.dim
            }
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: naomiCamera.error === "none" ? Lang.t("Камера не найдена", "No camera found")
                                                   : Lang.t("Камера не включилась", "The camera did not start")
                font.family: Theme.sans; font.pixelSize: 19; font.weight: Font.Medium
                color: Theme.text
            }
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                visible: text !== ""
                text: page.shotNote
                font.family: Theme.sans; font.pixelSize: 15
                color: Theme.muted
            }
        }
    }

    property string shotNote: ""
    Connections {
        target: naomiCamera
        function onShotSaved(path) { naomiGallery.rescan() }
        function onShotFailed() { failNote.show() }
    }

    // «снимок не сохранён» — ненадолго над кнопкой
    Text {
        id: failNote
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: controls.top; anchors.bottomMargin: 6
        property string note: ""
        text: note !== "" ? note : Lang.t("Снимок не сохранён", "Photo was not saved")
        font.family: Theme.sans; font.pixelSize: 15
        color: Theme.bad
        opacity: 0
        function show(what) { note = what || ""; opacity = 1; failHide.restart() }
        Behavior on opacity { NumberAnimation { duration: 200 } }
        Timer { id: failHide; interval: 2500; onTriggered: failNote.opacity = 0 }
    }

    // ── переключатель «Фото | Видео» — над кнопкой съёмки; во время записи не трогается ──
    Row {
        id: modeRow
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: controls.top; anchors.bottomMargin: 10
        spacing: 6
        opacity: naomiCamera.recording ? 0.35 : 1
        Behavior on opacity { NumberAnimation { duration: 160 } }
        Repeater {
            model: 2
            Rectangle {
                id: modeTab
                required property int index
                readonly property bool on: (index === 1) === page.videoMode
                width: modeText.width + 28; height: 32; radius: 16
                color: on ? "#1b1b18" : "transparent"
                Text {
                    id: modeText
                    anchors.centerIn: parent
                    text: modeTab.index === 0 ? Lang.t("Фото", "Photo") : Lang.t("Видео", "Video")
                    font.family: Theme.sans; font.pixelSize: 15; font.weight: Font.Medium
                    color: modeTab.on ? Theme.amber : Theme.muted
                }
                TapHandler {
                    margin: 6
                    enabled: !naomiCamera.recording
                    onTapped: page.videoMode = modeTab.index === 1
                }
            }
        }
    }

    // ── низ: последний снимок, кнопка съёмки, смена камеры ──
    Item {
        id: controls
        anchors.left: parent.left; anchors.right: parent.right
        // посередине между кадром и низом экрана (с местом под переключатель режима), но не ниже 50 точек от
        // края (там жест «домой»)
        y: Math.min(parent.height - height - 50,
                    finder.y + finder.height + 42 + (parent.height - finder.y - finder.height - 42 - height) / 2)
        height: 84

        // последний снимок → «Галерея»
        Rectangle {
            id: last
            anchors.verticalCenter: parent.verticalCenter
            x: 34
            width: 52; height: 52; radius: 14
            color: "#1b1b18"
            clip: true
            opacity: 1 - 0.4 * lastFlash.level
            TapFlash { id: lastFlash }
            Image {
                anchors.fill: parent
                visible: naomiCamera.lastShot.toString() !== ""
                source: naomiCamera.lastShot
                sourceSize.width: 160; sourceSize.height: 160
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                cache: false
            }
            Text {
                anchors.centerIn: parent
                visible: naomiCamera.lastShot.toString() === ""
                text: "photo_library"
                font.family: "Material Symbols Rounded"; font.pixelSize: 24
                color: Theme.muted
            }
            // скруглённые углы поверх картинки: clip у Rectangle режет прямоугольником
            Rectangle {
                anchors.fill: parent; anchors.margins: -4
                radius: 18; color: "transparent"
                border.width: 4; border.color: "#000000"
            }
            TapHandler { margin: 10; onTapped: { lastFlash.go(); page.openGallery() } }
        }

        // кнопка съёмки: кольцо и круг; круг сжимается под пальцем
        Item {
            id: shutter
            anchors.centerIn: parent
            width: 78; height: 78
            enabled: naomiCamera.active && !naomiCamera.shooting
            opacity: naomiCamera.active ? 1 : 0.35
            Rectangle {
                anchors.fill: parent; radius: width / 2
                color: "transparent"
                border.width: 4; border.color: Theme.text
            }
            // фото — белый круг; видео — красный круг, во время записи — красный квадрат («стоп»)
            Rectangle {
                anchors.centerIn: parent
                width: naomiCamera.recording ? 30 : 62
                height: width
                radius: naomiCamera.recording ? 7 : 31
                color: page.videoMode ? "#e5484d" : Theme.text
                scale: shutterTap.pressed || naomiCamera.shooting ? 0.86 : 1
                Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }
                Behavior on width { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
                Behavior on radius { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
                Behavior on color { ColorAnimation { duration: 160 } }
            }
            TapHandler {
                id: shutterTap
                onTapped: page.shoot()
            }
        }

        // смена камеры
        Item {
            anchors.verticalCenter: parent.verticalCenter
            anchors.right: parent.right; anchors.rightMargin: 34
            width: 52; height: 52
            visible: naomiCamera.count > 1
            enabled: !naomiCamera.recording
            opacity: (naomiCamera.recording ? 0.35 : 1) * (1 - 0.4 * flipFlash.level)
            TapFlash { id: flipFlash }
            Rectangle { anchors.fill: parent; radius: 26; color: "#1b1b18" }
            Text {
                anchors.centerIn: parent
                text: "cameraswitch"
                font.family: "Material Symbols Rounded"; font.pixelSize: 26
                color: Theme.text
            }
            TapHandler { margin: 10; onTapped: { flipFlash.go(); naomiCamera.flip() } }
        }
    }
}
