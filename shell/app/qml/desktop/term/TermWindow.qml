// Окно «Терминала» на столе (docs/TERMINAL.md) — как окно браузера (WebWindow): полоса 40 с вкладками и «+»
// (TermStrip), справа «в док» (режим панели) и крестик (сворачивает; с Shift — закрыть терминал), под ней — текст
// открытой вкладки (TermView). Полоса и текст — одно целое: углы «непрерывные», рамка .16 поверх; фон текста — уголь
// окна, поэтому углы ничем не срезаются. Тянут за пустое место полосы, двойной щелчок — развернуть; развёрнутое тянут
// дальше 5 точек — прежний размер под курсором; размер — за невидимую рамку (EdgeGrip), не меньше 480 × 280.
// Режим дока — без полосы, текст во всю свободную область, вкладки — на панели. Появляется и уходит как окна НаомиОС:
// растёт от 0,96 и проявляется. Перетащили файлы из «Файлов» — их пути в строку, в кавычках.
import QtQuick
import QtQuick.Shapes
import Naomi.Desk
import ".."

Item {
    id: win
    property var st                       // TermState
    property Item area                    // стол без панели
    property bool active: false
    property bool minimized: false
    property bool maximized: false
    property bool panelMode: false
    property rect box                     // рамка окна с полосой (не развёрнутого)
    signal activated()
    signal closed()
    signal panelToggled()
    signal closeClicked(int modifiers)
    signal saveRequested()
    signal textMenu()                     // правая кнопка по тексту — «Копировать / Вставить»

    readonly property alias view: view
    readonly property bool barShown: !panelMode
    readonly property real barH: barShown ? DeskStyle.webBarH : 0
    readonly property rect frame: panelMode || maximized ? Qt.rect(0, 0, area.width, area.height) : box
    readonly property real e: DeskStyle.corner(width, height)
    readonly property size minSize: Qt.size(480, 280)
    // пока окно тянут или растягивают, его место — четыре числа, а не рамка box: как в окне браузера
    // (web/WebWindow.qml; docs/DESKTOP.md, «Шаг мыши дорожал по ходу движения»)
    property bool live: false
    property real liveX: 0
    property real liveY: 0
    property real liveW: 0
    property real liveH: 0
    function liveStart() { liveX = box.x; liveY = box.y; liveW = box.width; liveH = box.height; live = true }
    function liveEnd() {
        if (!live)
            return
        box = Qt.rect(liveX, liveY, liveW, liveH)
        live = false
    }
    readonly property real pixelScale: typeof naomiDesk !== "undefined" && naomiDesk.pixelScale > 0 ? naomiDesk.pixelScale : 1
    x: live ? liveX : frame.x
    y: live ? liveY : frame.y
    width: live ? liveW : frame.width
    height: live ? liveH : frame.height

    function activate() { activated() }
    function takeFocus() { view.forceActiveFocus() }
    property bool closing: false
    property bool shown: false
    Component.onCompleted: shown = true
    function close() {
        if (closing)
            return
        closing = true
        shown = false
    }
    // перетаскивание файлов (Desktop.qml): пути — в строку, каждый в кавычках, как их вставил бы терминал Linux
    function dragOver(p) {}
    function dropAt(p, paths) {
        if (!paths.length)
            return
        view.insert(paths.map(s => "'" + s.replace(/'/g, "'\\''") + "'").join(" ") + " ")
        activate()
    }

    visible: shown && !minimized || opacity > 0
    opacity: shown && !minimized ? 1 : 0
    scale: shown && !minimized ? 1 : 0.96
    Behavior on opacity { NumberAnimation { duration: win.shown && !win.minimized ? 180 : 140; easing.type: Easing.OutCubic } }
    Behavior on scale { NumberAnimation { duration: win.shown && !win.minimized ? 180 : 140; easing.type: Easing.OutCubic } }
    onOpacityChanged: if (closing && opacity === 0) closed()
    onActiveChanged: if (active && !minimized && !(st && st.renaming >= 0)) takeFocus()

    // ---------- фон ----------
    Shape {
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            fillColor: DeskStyle.bg
            strokeColor: "transparent"
            PathPolyline { path: DeskStyle.outline(0, 0, win.width, win.height, win.e) }
        }
    }

    // ---------- текст ----------
    TermView {
        id: view
        y: win.barH
        width: win.width
        height: win.height - win.barH
        session: naomiTerm.activeSession
        fontFamily: DeskStyle.mono
        fontSize: 14
        pixel: naomiDesk.pixelScale
        // мигает, только пока окно в фокусе и стол кто-то смотрит
        blink: win.active && !win.minimized && naomiStream.connected && naomiStream.desktop && !naomiStream.deskAway
        onGridChanged: naomiTerm.setSize(cols, rows)
        Component.onCompleted: naomiTerm.setSize(cols, rows)
        onMenuRequested: win.textMenu()
        onShortcut: (name, arg) => {
            if (name === "new")
                win.st.newHere()
            else if (name === "close")
                win.st.close(naomiTerm.active)
            else if (name === "cycle")
                naomiTerm.cycle(arg)
            else if (name === "select")
                naomiTerm.select(arg)
        }
    }

    // ---------- полоса ----------
    Item {
        id: bar
        visible: win.barShown
        width: win.width
        height: DeskStyle.webBarH

        Rectangle {   // линия снизу
            y: DeskStyle.webBarH - 1
            width: parent.width; height: 1
            color: DeskStyle.amberA(DeskStyle.line)
        }
        // пустое место: тянут — окно едет (не выше панели); двойной щелчок — развернуть / вернуть
        MouseArea {
            anchors.fill: parent
            cursorShape: pressed && dragging ? Qt.ClosedHandCursor : Qt.ArrowCursor
            // где нажали и где тогда было окно — числами (см. live выше)
            property real startX: 0
            property real startY: 0
            property real fromX: 0
            property real fromY: 0
            property bool dragging: false
            function grab(p) { startX = p.x; startY = p.y; fromX = win.box.x; fromY = win.box.y }
            function drop() {
                if (!dragging)
                    return
                dragging = false
                win.liveEnd()
                win.saveRequested()
            }
            onPressed: (m) => {
                win.activate()
                grab(mapToItem(win.area, m.x, m.y))
                dragging = !win.maximized
                if (dragging)
                    win.liveStart()
            }
            onPositionChanged: (m) => {
                const p = mapToItem(win.area, m.x, m.y)
                if (!dragging) {
                    if (Math.hypot(p.x - startX, p.y - startY) < 5)
                        return
                    // развёрнутое: вернуть прежний размер под курсором — та же доля ширины, тот же отступ сверху
                    const fx = startX / win.area.width, b = win.box
                    win.box = Qt.rect(p.x - fx * b.width, p.y - startY, b.width, b.height)
                    win.maximized = false
                    grab(p)
                    win.liveStart()
                    dragging = true
                }
                // на целые пиксели кадра: окно между пикселями пересчитывается в каждом кадре заново
                const s = win.pixelScale
                win.liveX = Math.round((fromX + p.x - startX) * s) / s
                win.liveY = Math.max(0, Math.round((fromY + p.y - startY) * s) / s)
            }
            onReleased: drop()
            onCanceled: drop()
            onDoubleClicked: {
                win.maximized = !win.maximized
                win.saveRequested()
            }
        }

        TermStrip {
            x: 8; y: 5
            width: Math.max(0, panelButton.x - DeskStyle.webGrabGap - x)
            tabs: naomiTerm.tabs
            active: naomiTerm.active
            renaming: win.st.renaming
            onTabPressed: (id, button) => win.st.pressed(id, button)
            onTabDoubleClicked: (id) => win.st.startRename(id)
            onTabClosed: (id) => win.st.close(id)
            onTabRenamed: (id, name) => win.st.rename(id, name)
            onRenameCancelled: win.st.cancelRename()
            onPlusClicked: win.st.plus()
        }

        WinButton {
            id: panelButton
            x: win.width - 6 - 2 * 30 - 2; y: 5
            glyph: "panel"
            unit: 0.9545
            line: 1.5
            onClicked: win.panelToggled()
        }
        WinButton {
            x: win.width - 6 - 30; y: 5
            glyph: "close"
            danger: true
            unit: 5.25 / 4.5
            line: 1.5
            onClicked: (mods) => win.closeClicked(mods)
        }
    }

    // ---------- рамка ----------
    Shape {
        z: 999
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            fillColor: "transparent"
            strokeColor: DeskStyle.amberA(DeskStyle.line)
            strokeWidth: 1
            PathPolyline { path: DeskStyle.outline(0.5, 0.5, win.width - 1, win.height - 1, Math.max(0, win.e - 0.5)) }
        }
    }

    // ---------- размер: невидимая рамка (окно с полосой, не развёрнутое) ----------
    component Edge: EdgeGrip {
        visible: win.barShown && !win.maximized
        // где нажали и какой тогда была рамка — числами (см. live у окна)
        property real startX: 0
        property real startY: 0
        property real fromX: 0
        property real fromY: 0
        property real fromW: 0
        property real fromH: 0
        function drop() {
            if (!win.live)
                return
            win.liveEnd()
            win.saveRequested()
        }
        onPressed: (m) => {
            win.activate()
            const p = mapToItem(win.area, m.x, m.y), b = win.box
            startX = p.x; startY = p.y
            fromX = b.x; fromY = b.y; fromW = b.width; fromH = b.height
            win.liveStart()
        }
        onPositionChanged: (m) => {
            if (!pressed || !win.live)
                return
            const p = mapToItem(win.area, m.x, m.y), dx = p.x - startX, dy = p.y - startY
            const minW = win.minSize.width, minH = win.minSize.height
            let x = fromX, y = fromY, w = fromW, h = fromH
            if (pull.x > 0) w = Math.max(minW, fromW + dx)
            if (pull.x < 0) { w = Math.max(minW, fromW - dx); x = fromX + fromW - w }
            if (pull.y > 0) h = Math.max(minH, fromH + dy)
            if (pull.y < 0) {
                h = Math.max(minH, fromH - dy)
                y = Math.max(0, fromY + fromH - h)
                h = fromY + fromH - y
            }
            win.liveX = x; win.liveY = y; win.liveW = w; win.liveH = h
        }
        onReleased: drop()
        onCanceled: drop()
    }
    Edge { sx: -1 }
    Edge { sx: 1 }
    Edge { sy: -1 }
    Edge { sy: 1 }

    // нажатие в окне — окно наверх (и дальше — тому, на что нажали)
    MouseArea {
        anchors.fill: parent
        z: 1000
        acceptedButtons: Qt.AllButtons
        Component.onCompleted: cursorShape = undefined   // без формы: иначе стрелка закрыла бы курсор текста
        onPressed: (m) => { win.activate(); m.accepted = false }
    }
}
