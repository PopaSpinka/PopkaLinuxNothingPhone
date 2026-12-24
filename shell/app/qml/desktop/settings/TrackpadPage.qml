// «Настройки» → «Трекпад» (выбор пользователя 22 ноября 2026 — вариант 04 «Карточки» из десяти макетов): каждая
// возможность трекпада — своя карточка: рисунок трекпада с жестом (под мышью жест движется, иначе стоит кадром),
// название и одно управление. Внизу «Проверка»: слева настоящие пальцы на трекпаде приставки и что распознано
// (naomiStream.padTouch — приставка шлёт, пока раздел открыт), справа поле — мишени, плашка, список.
// Значения — sw.touch (trackpad.conf стола); курсор, щелчки, прокрутку и жесты по ним делает приставка (сообщение
// Pad; docs/PI.md, «Трекпад как на Mac»). По умолчанию — как трекпад на Mac пользователя.
import QtQuick
import Naomi.Ui as Ui
import ".."
import "touch.js" as Touch

Item {
    id: page
    property var sw
    readonly property var cfg: sw.touch
    implicitHeight: col.height
    readonly property real cardW: Math.floor((width - 2 * 10) / 3)
    readonly property int swipeFingers: cfg.drag === 1 ? 4 : 3   // три пальца заняты перетаскиванием — смахивают четырьмя
    readonly property string swipeWord: swipeFingers === 4 ? Ui.Lang.t("четырьмя пальцами", "with four fingers") : Ui.Lang.t("тремя пальцами", "with three fingers")
    readonly property var artCfg: ({ swipeFingers: swipeFingers, palm: cfg.palm, jitter: cfg.jitter, right: cfg.right, drag: cfg.drag })
    // часы примеров: идут, пока мышь над карточкой
    property real clock: 0
    property int hovering: 0
    FrameAnimation {
        running: page.hovering > 0 && page.visible
        onTriggered: page.clock += frameTime
    }
    readonly property var onOff: [{ v: false, name: Ui.Lang.t("Выкл", "Off") }, { v: true, name: Ui.Lang.t("Вкл", "On") }]
    function reset() {   // как трекпад на Mac пользователя
        cfg.speed = 50; cfg.accel = 1; cfg.tap = true; cfg.right = 1; cfg.drag = 1; cfg.hold = 700
        cfg.natural = true; cfg.sspeed = 50; cfg.inertia = 1; cfg.pinch = true; cfg.jitter = 1
        cfg.palm = true; cfg.typing = true; cfg.pin = true; cfg.swSide = 1; cfg.swUp = 1; cfg.swDown = 0
    }

    component Card: Rectangle {
        id: card
        property string title
        property string note
        property string demo
        default property alias control: slot.data
        width: page.cardW
        height: 12 + art.height + 10 + 36 + 8 + 30 + 12
        color: DeskStyle.surface
        border.width: 1
        border.color: DeskStyle.amberA(hov.containsMouse ? 0.36 : DeskStyle.line)
        MouseArea {
            id: hov
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.NoButton
            onContainsMouseChanged: page.hovering += containsMouse ? 1 : -1
            Component.onDestruction: if (containsMouse) --page.hovering
            TouchArt {
                id: art
                x: 12; y: 12
                width: card.width - 24
                demo: card.demo
                t: hov.containsMouse ? page.clock : Touch.still(card.demo)
                cfg: page.artCfg
            }
            Text {
                x: 12; y: art.y + art.height + 10
                width: card.width - 24
                elide: Text.ElideRight
                text: card.title
                font.family: DeskStyle.sans
                font.pixelSize: 15
                color: DeskStyle.text
            }
            Text {
                x: 12; y: art.y + art.height + 10 + 20
                width: card.width - 24
                elide: Text.ElideRight
                text: card.note
                font.family: DeskStyle.mono
                font.pixelSize: 12
                color: DeskStyle.dim
            }
            Item {
                id: slot
                x: 12; y: card.height - 12 - 30
                width: card.width - 24
                height: 30
            }
        }
    }
    component Pick: Choice { width: parent.width }
    component Flip: Row {   // «Выкл · Вкл»
        id: flip
        property bool on
        signal moved(bool on)
        spacing: 6
        NButton { width: (flip.parent.width - 6) / 2; height: 30; centered: true; text: Ui.Lang.t("Выкл", "Off"); tone: flip.on ? "off" : "on"; onClicked: flip.moved(false) }
        NButton { width: (flip.parent.width - 6) / 2; height: 30; centered: true; text: Ui.Lang.t("Вкл", "On"); tone: flip.on ? "on" : "off"; onClicked: flip.moved(true) }
    }
    component Step: Stepper { anchors.horizontalCenter: parent.horizontalCenter }

    Column {
        id: col
        width: page.width
        spacing: 16

        Head { width: col.width; num: "01"; title: Ui.Lang.t("ТРЕКПАД", "TRACKPAD"); info: Ui.Lang.t("наведите мышь на карточку — трекпад покажет жест", "hover over a card — the trackpad shows the gesture") }
        Grid {
            columns: 3
            spacing: 10
            Card {
                title: Ui.Lang.t("Указатель", "Pointer"); note: Ui.Lang.t("скорость курсора", "cursor speed"); demo: "move"
                Step { value: page.cfg.speed; step: 5; unit: "%"; onMoved: (v) => page.cfg.speed = v }
            }
            Card {
                title: Ui.Lang.t("Ускорение", "Acceleration"); note: Ui.Lang.t("быстрый ход уносит дальше", "fast moves go farther"); demo: "accel"
                Pick {
                    options: [{ v: 0, name: Ui.Lang.t("Выкл", "Off") }, { v: 1, name: Ui.Lang.t("Как на Mac", "Like a Mac") }, { v: 2, name: Ui.Lang.t("Сильное", "Strong") }]
                    value: page.cfg.accel; onMoved: (v) => page.cfg.accel = v
                }
            }
            Card {
                title: Ui.Lang.t("Касание — щелчок", "Tap to click"); note: Ui.Lang.t("касание вместо нажатия", "tap instead of pressing"); demo: "tap"
                Flip { on: page.cfg.tap; onMoved: (v) => page.cfg.tap = v }
            }
            Card {
                title: Ui.Lang.t("Правый щелчок", "Right click"); note: Ui.Lang.t("касанием или нажатием", "by tap or press"); demo: "right"
                Pick {
                    options: [{ v: 1, name: Ui.Lang.t("Два пальца", "Two fingers") }, { v: 2, name: Ui.Lang.t("Правый угол", "Right corner") }, { v: 0, name: Ui.Lang.t("Выкл", "Off") }]
                    value: page.cfg.right; onMoved: (v) => page.cfg.right = v
                }
            }
            Card {
                title: Ui.Lang.t("Перетаскивание", "Dragging"); note: Ui.Lang.t("окна, файлы, выделение", "windows, files, selection"); demo: "drag"
                Pick {
                    options: [{ v: 1, name: Ui.Lang.t("Три пальца", "Three fingers") }, { v: 2, name: Ui.Lang.t("Два касания", "Double tap") }, { v: 0, name: Ui.Lang.t("Нажатием", "By pressing") }]
                    value: page.cfg.drag; onMoved: (v) => page.cfg.drag = v
                }
            }
            Card {
                title: Ui.Lang.t("Держать после снятия", "Hold after lifting"); note: Ui.Lang.t("три пальца: успеть вернуть", "three fingers: time to return"); demo: "hold"
                opacity: page.cfg.drag === 1 ? 1 : 0.45
                enabled: page.cfg.drag === 1
                Step { value: page.cfg.hold; from: 0; to: 1500; step: 100; unit: Ui.Lang.t("мс", "ms"); onMoved: (v) => page.cfg.hold = v }
            }
            Card {
                title: Ui.Lang.t("Прокрутка", "Scrolling"); note: Ui.Lang.t("куда едет страница", "which way the page goes"); demo: "scroll"
                Pick {
                    options: [{ v: true, name: Ui.Lang.t("За пальцами", "With fingers") }, { v: false, name: Ui.Lang.t("Как колесо", "Like a wheel") }]
                    value: page.cfg.natural; onMoved: (v) => page.cfg.natural = v
                }
            }
            Card {
                title: Ui.Lang.t("Скорость прокрутки", "Scroll speed"); note: Ui.Lang.t("двумя пальцами", "with two fingers"); demo: "scroll"
                Step { value: page.cfg.sspeed; step: 5; unit: "%"; onMoved: (v) => page.cfg.sspeed = v }
            }
            Card {
                title: Ui.Lang.t("Инерция", "Inertia"); note: Ui.Lang.t("страница катится после броска", "page coasts after a flick"); demo: "inertia"
                Pick {
                    options: [{ v: 0, name: Ui.Lang.t("Выкл", "Off") }, { v: 1, name: Ui.Lang.t("Обычная", "Normal") }, { v: 2, name: Ui.Lang.t("Длинная", "Long") }]
                    value: page.cfg.inertia; onMoved: (v) => page.cfg.inertia = v
                }
            }
            Card {
                title: Ui.Lang.t("Щипок — масштаб", "Pinch to zoom"); note: Ui.Lang.t("страница в браузере", "page in the browser"); demo: "pinch"
                Flip { on: page.cfg.pinch; onMoved: (v) => page.cfg.pinch = v }
            }
            Card {
                title: Ui.Lang.t("Смахнуть вбок", "Swipe sideways"); note: page.swipeWord; demo: "swipeSide"
                Pick {
                    options: [{ v: 1, name: Ui.Lang.t("Назад / вперёд", "Back / forward") }, { v: 2, name: Ui.Lang.t("Вкладки", "Tabs") }, { v: 0, name: Ui.Lang.t("Ничего", "Nothing") }]
                    value: page.cfg.swSide; onMoved: (v) => page.cfg.swSide = v
                }
            }
            Card {
                title: Ui.Lang.t("Смахнуть вверх", "Swipe up"); note: page.swipeWord; demo: "swipeUp"
                Pick {
                    options: [{ v: 1, name: Ui.Lang.t("Меню N", "N menu") }, { v: 0, name: Ui.Lang.t("Ничего", "Nothing") }]
                    value: page.cfg.swUp; onMoved: (v) => page.cfg.swUp = v
                }
            }
            Card {
                title: Ui.Lang.t("Смахнуть вниз", "Swipe down"); note: page.swipeWord; demo: "swipeDown"
                Pick {
                    options: [{ v: 0, name: Ui.Lang.t("Ничего", "Nothing") }, { v: 1, name: Ui.Lang.t("Меню N", "N menu") }]
                    value: page.cfg.swDown; onMoved: (v) => page.cfg.swDown = v
                }
            }
            Card {
                title: Ui.Lang.t("Дрожь пальца", "Finger jitter"); note: Ui.Lang.t("насколько гасить", "how much to damp"); demo: "jitter"
                Pick {
                    options: [{ v: 0, name: Ui.Lang.t("Слабо", "Light") }, { v: 1, name: Ui.Lang.t("Средне", "Medium") }, { v: 2, name: Ui.Lang.t("Сильно", "Strong") }]
                    value: page.cfg.jitter; onMoved: (v) => page.cfg.jitter = v
                }
            }
            Card {
                title: Ui.Lang.t("Лежащий палец, ладонь", "Resting finger, palm"); note: Ui.Lang.t("большой палец снизу", "thumb at the bottom"); demo: "rest"
                Pick {
                    options: [{ v: true, name: Ui.Lang.t("Не считать", "Ignore") }, { v: false, name: Ui.Lang.t("Считать", "Count") }]
                    value: page.cfg.palm; onMoved: (v) => page.cfg.palm = v
                }
            }
            Card {
                title: Ui.Lang.t("Пауза при печати", "Pause while typing"); note: Ui.Lang.t("касания под клавиши не идут", "touches ignored while typing"); demo: "typing"
                Flip { on: page.cfg.typing; onMoved: (v) => page.cfg.typing = v }
            }
            Card {
                title: Ui.Lang.t("Замирать при щелчке", "Freeze on click"); note: Ui.Lang.t("курсор не съезжает от нажатия", "cursor stays put when pressing"); demo: "pin"
                Flip { on: page.cfg.pin; onMoved: (v) => page.cfg.pin = v }
            }
            Card {
                title: Ui.Lang.t("Как на Mac", "Like a Mac"); note: Ui.Lang.t("вернуть всё, как было", "restore everything"); demo: "move"
                NButton { width: parent.width; height: 30; centered: true; text: Ui.Lang.t("Сбросить", "Reset"); onClicked: page.reset() }
            }
        }

        // ---------- проверка ----------
        Head { width: col.width; num: "02"; title: Ui.Lang.t("ПРОВЕРКА", "TEST"); info: live.what }
        Row {
            spacing: 22
            Column {
                id: live
                width: 200
                spacing: 8
                readonly property var touch: naomiStream.padTouch
                readonly property var fingers: touch && touch.fingers ? touch.fingers : []
                readonly property int counted: fingers.filter(f => !f.off).length
                readonly property var modes: Ui.Lang.en
                    ? ["", "cursor", "two fingers", "scrolling", "pinch", "three fingers", "dragging",
                       "fingers lifted, button held", "swipe", "gesture ended"]
                    : ["", "курсор", "два пальца", "прокрутка", "щипок", "три пальца", "перетаскивание",
                       "пальцы сняты, кнопка держится", "смахивание", "жест закончен"]
                readonly property string what: {
                    if (!touch || touch.mode === undefined)
                        return Ui.Lang.t("положите пальцы на трекпад", "put your fingers on the trackpad")
                    const m = modes[touch.mode] || ""
                    const b = touch.buttons === 1 ? Ui.Lang.t("левая нажата", "left pressed") : touch.buttons === 2 ? Ui.Lang.t("правая нажата", "right pressed") : ""
                    const n = fingers.length ? Ui.Lang.t("пальцев ", "fingers ") + counted + (fingers.length > counted ? Ui.Lang.t(" + лежит ", " + resting ") + (fingers.length - counted) : "") : ""
                    return [n, m, b].filter(s => s !== "").join(" · ") || Ui.Lang.t("положите пальцы на трекпад", "put your fingers on the trackpad")
                }
                TouchArt { width: parent.width; live: live.fingers }
                Text {
                    width: parent.width
                    wrapMode: Text.Wrap
                    lineHeight: 1.3
                    text: "<font color=\"" + DeskStyle.text + "\">" + Ui.Lang.t("ваши пальцы", "your fingers") + "</font><br>" + Ui.Lang.t("пустой кружок — палец не считается", "hollow circle — finger not counted")
                    font.family: DeskStyle.mono
                    font.pixelSize: 12
                    color: DeskStyle.muted
                }
            }
            Rectangle {   // поле: мишени, плашка, список
                id: field
                width: col.width - 200 - 22
                height: 190
                color: DeskStyle.surface
                border.width: 1
                border.color: DeskStyle.amberA(DeskStyle.line)
                radius: 2
                clip: true
                property int hits: 0
                // что произошло: [событие, числа]; слова — в saidText, чтобы надпись менялась вместе с языком
                property var said: ["hint"]
                readonly property string saidText: {
                    const a = said
                    switch (a[0]) {
                    case "right": return Ui.Lang.t("правый щелчок", "right click")
                    case "left": return Ui.Lang.t("левый щелчок — мимо мишени", "left click — missed the target")
                    case "double": return Ui.Lang.t("двойной щелчок — мимо мишени", "double click — missed the target")
                    case "rightHit": return Ui.Lang.t("правый щелчок — в мишень", "right click — on target")
                    case "leftHit": return Ui.Lang.t("левый щелчок · попаданий ", "left click · hits ") + a[1]
                    case "doubleHit": return Ui.Lang.t("двойной щелчок — в мишень", "double click — on target")
                    case "taken": return Ui.Lang.t("плашка взята", "tile grabbed")
                    case "drag": return Ui.Lang.t("перетаскивание: ", "dragging: ") + a[1] + ", " + a[2]
                    case "drop": return Ui.Lang.t("отпущено: ", "dropped: ") + a[1] + ", " + a[2]
                    case "scroll": return Ui.Lang.t("прокрутка: строка ", "scrolling: row ") + a[1]
                    default: return Ui.Lang.t("щёлкните по кружку, перетащите плашку, прокрутите список", "click a circle, drag the tile, scroll the list")
                    }
                }
                readonly property real areaW: width - list.width
                MouseArea {   // мимо мишеней: правый щелчок виден и здесь
                    width: field.areaW; height: field.height - 26
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: (m) => field.said = [m.button === Qt.RightButton ? "right" : "left"]
                    onDoubleClicked: field.said = ["double"]
                }
                Repeater {
                    model: [[24, 22], [118, 40], [208, 16]]
                    delegate: Rectangle {
                        id: target
                        required property var modelData
                        x: modelData[0]; y: modelData[1]
                        width: 34; height: 34; radius: 17
                        color: flash.running ? DeskStyle.amberA(0.36) : "transparent"
                        border.width: 1.5
                        border.color: DeskStyle.amberA(tArea.containsMouse ? 1 : 0.36)
                        Rectangle { anchors.centerIn: parent; width: 6; height: 6; radius: 3; color: DeskStyle.amber }
                        Timer { id: flash; interval: 180 }
                        MouseArea {
                            id: tArea
                            anchors.fill: parent
                            hoverEnabled: true
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            onClicked: (m) => {
                                flash.restart()
                                if (m.button === Qt.RightButton) {
                                    field.said = ["rightHit"]
                                } else {
                                    ++field.hits
                                    field.said = ["leftHit", field.hits]
                                }
                            }
                            onDoubleClicked: field.said = ["doubleHit"]
                        }
                    }
                }
                Rectangle {   // плашка
                    id: tile
                    x: 24; y: 96
                    width: 112; height: 40
                    color: tileArea.pressed ? DeskStyle.amberA(0.12) : DeskStyle.bg
                    border.width: 1
                    border.color: DeskStyle.amberA(0.36)
                    Rectangle { width: 3; height: parent.height; color: DeskStyle.amber }
                    Text {
                        anchors.centerIn: parent
                        text: Ui.Lang.t("ПЕРЕТАЩИТЕ", "DRAG ME")
                        font.family: DeskStyle.mono
                        font.pixelSize: 11
                        font.letterSpacing: 11 * 0.1
                        color: DeskStyle.amber
                    }
                    MouseArea {
                        id: tileArea
                        anchors.fill: parent
                        drag.target: tile
                        drag.threshold: 0
                        drag.minimumX: 0; drag.maximumX: field.areaW - tile.width
                        drag.minimumY: 0; drag.maximumY: field.height - 26 - tile.height
                        onPressed: field.said = ["taken"]
                        onPositionChanged: if (pressed) field.said = ["drag", Math.round(tile.x), Math.round(tile.y)]
                        onReleased: field.said = ["drop", Math.round(tile.x), Math.round(tile.y)]
                    }
                }
                WheelTest {
                    id: list
                    x: field.width - width
                    width: 170
                    height: field.height - 26
                    onPosChanged: field.said = ["scroll", Math.round(pos / rowH) + 1]
                }
                Rectangle {   // что произошло
                    y: field.height - 26
                    width: field.width; height: 26
                    color: DeskStyle.bg
                    Rectangle { width: parent.width; height: 1; color: DeskStyle.amberA(DeskStyle.line) }
                    Text {
                        x: 10
                        width: parent.width - 20
                        height: parent.height
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                        text: field.saidText
                        font.family: DeskStyle.mono
                        font.pixelSize: 12
                        color: DeskStyle.muted
                    }
                }
            }
        }
        Text {
            width: col.width
            wrapMode: Text.Wrap
            lineHeight: 1.3
            text: Ui.Lang.t("трекпад приставки; в окне Mac — как в macOS", "the set-top box trackpad; in the Mac window — as in macOS")
            font.family: DeskStyle.mono
            font.pixelSize: 12
            color: DeskStyle.dim
        }
    }
}
