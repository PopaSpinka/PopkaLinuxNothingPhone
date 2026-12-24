// Окно браузера на столе (docs/WEB.md; webframe_* в bcdesk.c). Страница — окно программы naomi-web (клиент Wayland),
// она рисует в пикселях кадра стола (1,5 на точку) — показываем её буфер 1:1, уменьшенным в 1,5 раза; размер просим
// «полным экраном» нужного размера (как bcdesk у Chromium с --kiosk). Над страницей — своя полоса 40: звезда
// «Избранного», вкладки и «+» (WebStrip), загрузки, «в панель» и крестик (сворачивает; с Shift — закрыть браузер).
// Полоса и страница — одно целое: углы «непрерывные», верхние — у полосы, нижние — у страницы, рамка .16 поверх.
//   Тянут за пустое место полосы, двойной щелчок — развернуть; развёрнутое тянут дальше 5 точек — возвращается к
//   прежнему размеру под курсором. Размер — за невидимую рамку 12 точек снаружи (EdgeGrip), не меньше 640 × 400.
//   Режим панели — без полосы, страница во всю свободную область, вкладки — на панели.
//   Видео на весь экран — весь стол, поверх панели, прямые углы.
import QtQuick
import QtQuick.Shapes
import QtWayland.Compositor
import Naomi.Desk
import ".."

Item {
    id: win
    property var st                       // WebState
    property var toplevel
    property var xdgSurface
    property Item area                    // стол без панели
    property bool active: false
    property bool minimized: false
    property bool maximized: false
    property bool panelMode: false
    property rect box                     // рамка окна с полосой (не развёрнутого)
    property bool bookmarksOpen: false
    signal activated()
    signal closed()
    signal panelToggled()
    signal starClicked(real x, real y)    // где звезда — в координатах стола (список «Избранного» под ней)
    signal downloadActivated(var info)

    readonly property real k: 1.5         // пикселей кадра в точке стола
    readonly property bool fullscreen: deskWeb.fullscreen
    readonly property bool barShown: !panelMode && !fullscreen
    readonly property real barH: barShown ? DeskStyle.webBarH : 0
    readonly property rect frame: fullscreen ? Qt.rect(0, -area.y, area.width, area.height + area.y)
                                : panelMode || maximized ? Qt.rect(0, 0, area.width, area.height) : box
    readonly property real e: fullscreen ? 0 : DeskStyle.corner(width, height)
    // Пока окно тянут или растягивают, его место — четыре числа (live…), а не рамка box. Рамка — значение-прямоугольник:
    // каждое её чтение из JS оставляет в движке «ссылку», подписанную на «рамка сменилась», до ближайшей уборки
    // памяти. Рамка менялась на каждом шаге мыши и читалась привязками x, y, width, height — подписок набегало по
    // пять на шаг, и оповещение обходило их все: шаг мыши дорожал с 0,6 до 4,3 мс за 90 с движения
    // (docs/DESKTOP.md, «Шаг мыши дорожал по ходу движения»). Числа ссылок не оставляют.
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
    // для стола — как у окон «Файлов»: перетаскивание файлов в браузер не принимаем
    property bool closing: false
    function dragOver(p) {}
    function dropAt(p, paths) {}
    function takeFocus() { if (page.surface) page.takeFocus() }

    // свернуть и вернуть — как окна НаомиОС: тает и чуть уменьшается
    visible: opacity > 0
    opacity: minimized ? 0 : 1
    scale: minimized ? 0.96 : 1
    Behavior on opacity { NumberAnimation { duration: win.minimized ? 140 : 180; easing.type: Easing.OutCubic } }
    Behavior on scale { NumberAnimation { duration: win.minimized ? 140 : 180; easing.type: Easing.OutCubic } }

    // ---------- размер страницы → браузеру ----------
    readonly property size pagePixels: Qt.size(Math.round(width * k), Math.round((height - barH) * k))
    onPagePixelsChanged: {
        if (!live && page.surface && visible)
            hold()
        Qt.callLater(win.fit)   // ширина и высота меняются по очереди — браузеру один размер, но в этом же проходе
    }

    // ---------- смена вида без мусора ----------
    // Окно сменило размер скачком («в панель» и обратно, во весь стол, видео на весь экран). Страница перестраивается
    // не сразу (YouTube — 0,4 с), и раньше всё это время в окне нового вида лежал её кадр прежнего размера: пустая
    // полоса справа, потом растянутый кадр, потом настоящий. Теперь прежний кадр придержан (bufferLocked) и растянут
    // по ширине на новое место, а сменяется настоящим одним кадром стола — когда браузер сказал, что страница
    // нарисована в новом размере (deskWeb.pageResized), и прислал кадр. Замер — tools/desk-dock (docs/DESKTOP.md,
    // «Переход браузера в панель»). Пока окно тянут за край (live), этого нет: там размер идёт следом за мышью.
    property bool holding: false
    property size heldPixels                 // размер прежнего кадра
    property bool holdArmed: false           // браузер сказал «нарисована» — ждём её кадр (или 30 мс: он уже здесь)
    function hold() {
        const now = page.surface.destinationSize
        if (!holding) {
            if (now.width <= 0 || now.height <= 0 || (now.width === pagePixels.width && now.height === pagePixels.height))
                return
            heldPixels = now
            page.bufferLocked = true
            ghostFade.stop()
            ghost.opacity = 1
            holding = true
            deskWeb.mark("окно: прежний кадр придержан")
        }
        holdArmed = false
        holdSoon.stop()
        holdLimit.restart()
    }
    function release() {
        if (!holding)
            return
        holdLimit.stop()
        holdSoon.stop()
        holdArmed = false
        ghostFade.restart()   // до holding = false: картинка остаётся на виду и замирает
        holding = false
        page.bufferLocked = false
        deskWeb.mark("окно: настоящий кадр")
    }
    // знака нет (страница без скриптов, зависла); YouTube с видео на весь экран перестраивается 0,7–0,9 с
    Timer { id: holdLimit; interval: 1200; onTriggered: win.release() }
    Timer { id: holdSoon; onTriggered: win.release() }
    Connections {
        target: deskWeb
        enabled: win.holding
        function onPageResized(step) {
            if (step === 2) {            // кадр с новой раскладкой принят к показу: он следующий или уже пришёл
                win.holdArmed = true
                holdSoon.interval = 30
                holdSoon.restart()
            } else if (!win.holdArmed) { // разложена, кадр ушёл на отрисовку; главного знака может и не быть
                holdSoon.interval = 200
                holdSoon.restart()
            }
        }
    }
    Connections {
        target: win.holding ? page.surface : null
        function onRedraw() {
            const now = page.surface.destinationSize
            if (win.holdArmed && now.width === win.pagePixels.width && now.height === win.pagePixels.height)
                win.release()
        }
    }
    function fit() {   // браузер перезапускается (стол сменил масштаб) — старого окна уже нет, а таймер успел: мимо
        if (toplevel && toplevel.sendFullscreen && pagePixels.width > 0 && pagePixels.height > 0)
            toplevel.sendFullscreen(pagePixels)
        if (holding && typeof naomiDesk !== "undefined" && naomiDesk.flushClients)
            naomiDesk.flushClients()   // сейчас, а не после кадра стола: страница начинает перестраиваться раньше
    }
    onToplevelChanged: fit()

    // ---------- фон (полоса) ----------
    Shape {
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            fillColor: DeskStyle.bg
            strokeColor: "transparent"
            PathPolyline { path: DeskStyle.outline(0, 0, win.width, win.height, win.e) }
        }
    }

    // ---------- страница ----------
    Item {
        id: pageBox
        y: win.barH
        width: win.width
        height: win.height - win.barH
        // углы страницы: нижние (и верхние, когда полосы нет) — по контуру окна, геометрией (web_surface.h), а не
        // слоем с маской: тот стоил видеочипу четверти загрузки на ролике и пересоздавался на каждом шаге
        // растягивания окна (docs/AUDIT.md, этап 1)
        WebSurface {
            id: page
            outline: Qt.rect(0, -win.barH * win.k, win.width * win.k, win.height * win.k)
            corner: win.e * win.k
            pixel: win.k / naomiDesk.scale
            shellSurface: win.xdgSurface
            moveItem: Item {}
            width: win.holding ? win.pagePixels.width : surface ? surface.destinationSize.width : 0
            height: win.holding ? win.pagePixels.height : surface ? surface.destinationSize.height : 0
            // прежний кадр — по ширине нового места (страницы и раскладываются по ширине), от верхнего левого угла
            picture: win.holding ? Qt.rect(0, 0, win.pagePixels.width,
                                           win.heldPixels.height * win.pagePixels.width / win.heldPixels.width)
                                 : Qt.rect(0, 0, 0, 0)
            scale: 1 / win.k
            transformOrigin: Item.TopLeft
            onSurfaceDestroyed: win.closed()
            // форма курсора над страницей — та, что поставила страница (текст, ссылка, «занято»): браузер говорит её
            // столу (deskWeb.cursorShape); стол — зрителю, курсор рисует он (docs/DESKTOP.md, «Курсор»)
            HoverHandler { cursorShape: deskWeb.cursorShape }
        }
        // Прежний кадр на новом месте — отдельной картинкой поверх страницы: пока страница перестраивается, видна
        // только она (страница под ней спрятана); пришёл настоящий кадр — картинка замирает и тает за 0,14 с, а под
        // ней уже живая страница. Без неё смена была бы скачком, а YouTube перестраивается в два приёма (сначала в
        // прежней раскладке с пустой полосой справа, через 80 мс — в новой) — растворение прячет и это
        ShaderEffectSource {
            id: ghost
            anchors.fill: parent
            visible: win.holding || ghostFade.running
            sourceItem: visible ? page : null
            hideSource: win.holding
            live: win.holding
            textureSize: Qt.size(Math.round(width * win.pixelScale), Math.round(height * win.pixelScale))
            NumberAnimation { id: ghostFade; target: ghost; property: "opacity"; from: 1; to: 0; duration: 140 }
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
            cursorShape: pressed && dragging ? Qt.ClosedHandCursor : Qt.ArrowCursor   // окно едет — «тащу»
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

        WebStrip {
            id: strip
            x: 8; y: 5
            width: Math.max(0, downloads.x - DeskStyle.webGrabGap - x)
            st: win.st
            withStar: true
            bookmarksOpen: win.bookmarksOpen
            onStarClicked: {
                const p = strip.mapToItem(win.area.parent, 0, DeskStyle.appH + 5)
                win.starClicked(p.x, p.y + 6)
            }
        }

        // загрузки — справа налево от «в панель», через 6; новая — левее всех; не ставится, если строке тесно
        Row {
            id: downloads
            layoutDirection: Qt.RightToLeft
            spacing: 6
            x: panelButton.x - 6 - width
            y: 5
            Repeater {
                model: win.st.downloads
                delegate: WebDownload {
                    required property var modelData
                    info: modelData
                    visible: panelButton.x - 6 - x - width >= 8 + DeskStyle.webGhostW + DeskStyle.itemGap + DeskStyle.webActiveMin
                    onActivated: win.downloadActivated(modelData)
                }
            }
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
            onClicked: (mods) => {
                if (mods & Qt.ShiftModifier)
                    deskWeb.send({ type: "quit" })
                else
                    win.minimized = true
            }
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

    // ---------- размер: невидимая рамка снаружи (только окно с полосой, не развёрнутое) ----------
    // Внутрь окна край не заходит: там страница (окно naomi-web) — до самого края, со своей полосой прокрутки
    signal saveRequested()
    component Edge: EdgeGrip {
        inner: 0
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
            const minW = DeskStyle.webMin.width, minH = DeskStyle.webMin.height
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
    Edge { id: edgeL; sx: -1 }
    Edge { id: edgeR; sx: 1 }
    Edge { id: edgeT; sy: -1 }
    Edge { id: edgeB; sy: 1 }

    // нажатие в окне — окно наверх (и дальше — тому, на что нажали)
    MouseArea {
        anchors.fill: parent
        z: 1000
        acceptedButtons: Qt.AllButtons
        Component.onCompleted: cursorShape = undefined   // без формы: MouseArea ставит стрелку сама и закрыла бы формы под собой
        onPressed: (m) => { win.activate(); m.accepted = false }
    }
}
