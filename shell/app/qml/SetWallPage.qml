// «Настройки» → «Темы» → «Обои»: подгонка картинки под главный экран (2 декабря 2026, просьба владельца). На весь
// экран — сама картинка, поверх неё — главный экран как он есть (тот же HomeScreen, только не нажимается), чтобы
// сразу видеть, что окажется под строками и под строкой состояния. Один палец двигает, два — увеличивают
// (от «впритык» до ×6); за края экрана картинку не утащить — пустых полос не бывает. Касание без движения прячет
// и возвращает кнопки. «Готово» — naomiWallpaper.apply: из исходника вырезается ровно то, что на экране, и на главный
// идёт уже лёгкая вырезка (wallpaper_store.h). Пока двигают, показывается уменьшенная копия исходника (sourceSize) —
// тяжёлая картинка не тормозит; вырезка делается из настоящего исходника.
// Положение: cx, cy — какая точка картинки (в долях 0…1) стоит в середине экрана; zoom — увеличение.
import QtQuick
import Naomi.Ui

Item {
    id: page
    property string file: ""            // исходник (имя в naomiWallpaper.base); задаёт SettingsPage перед показом
    property bool active: false         // экран открыт
    signal backRequested()

    property real cx: 0.5
    property real cy: 0.5
    property real zoom: 1
    property bool tools: true
    property bool failed: false

    readonly property real maxZoom: 6
    readonly property bool ready: pic.status === Image.Ready && pic.implicitHeight > 0
    readonly property real aspect: ready ? pic.implicitWidth / pic.implicitHeight : 1
    // размер картинки на экране при zoom 1: закрывает экран целиком
    readonly property real baseW: Math.max(width, height * aspect)
    readonly property real picW: baseW * zoom
    readonly property real picH: picW / aspect

    // сколько точек исходника приходится на точку панели в выбранной части: меньше 0,6 — картинка мелкая для такого
    // увеличения и на экране будет мягкой (уменьшенная копия для подгонки не мельче двух экранов — её это не касается)
    readonly property real sharp: ready ? pic.implicitHeight / (picH * naomiDensity) : 1
    function clamp(v, a, b) { return Math.max(a, Math.min(b, v)) }
    function fit() {
        if (picW <= 0 || picH <= 0) return
        const mx = Math.min(0.5, width / (2 * picW)), my = Math.min(0.5, height / (2 * picH))
        cx = clamp(cx, mx, 1 - mx)
        cy = clamp(cy, my, 1 - my)
    }
    function pan(dx, dy) { cx -= dx / picW; cy -= dy / picH; fit() }
    // увеличить в f раз вокруг точки экрана (px, py): то, что под пальцами, остаётся под ними
    function zoomAt(px, py, f) {
        const z = clamp(zoom * f, 1, maxZoom)
        if (z === zoom) return
        const u = (px - pic.x) / picW, v = (py - pic.y) / picH
        zoom = z
        cx = (width / 2 - px) / picW + u
        cy = (height / 2 - py) / picH + v
        fit()
    }
    function reset() { zoom = 1; cx = 0.5; cy = 0.5; fit() }
    function load() {
        failed = false
        tools = true
        if (naomiWallpaper.file === file) { zoom = clamp(naomiWallpaper.scale, 1, maxZoom); cx = naomiWallpaper.cx; cy = naomiWallpaper.cy }
        else { zoom = 1; cx = 0.5; cy = 0.5 }
        fit()
    }
    onActiveChanged: if (active) load()
    onFileChanged: load()
    onReadyChanged: fit()
    onWidthChanged: fit()
    onHeightChanged: fit()

    Rectangle { anchors.fill: parent; color: Theme.canvas }

    Item {
        id: stage
        anchors.fill: parent
        clip: true
        Image {
            id: pic
            source: page.file !== "" && (page.active || page.visible) ? naomiWallpaper.base + encodeURIComponent(page.file) : ""
            // не больше ~2 экранов по длинной стороне: хватает, чтобы подгонять, и тяжёлый исходник не грузит телефон
            sourceSize: Qt.size(Math.round(2 * page.height * naomiDensity), Math.round(2 * page.height * naomiDensity))
            autoTransform: true
            asynchronous: true
            smooth: true
            width: page.picW
            height: page.picH
            x: page.width / 2 - page.cx * page.picW
            y: page.height / 2 - page.cy * page.picH
        }
        Spinner { anchors.centerIn: parent; visible: pic.status === Image.Loading }

        // Путь пальцев — по их положению (centroid), не по translation: в Qt 6.10+ она прыгает на порог жеста
        // (см. жесты в ShellView)
        DragHandler {
            id: drag
            target: null
            maximumPointCount: 1
            property point last
            onActiveChanged: if (active) last = centroid.position
            onCentroidChanged: {
                if (!active) return
                const p = centroid.position
                page.pan(p.x - last.x, p.y - last.y)
                last = p
            }
        }
        PinchHandler {
            id: pinch
            target: null
            minimumPointCount: 2
            maximumPointCount: 2
            rotationAxis.enabled: false
            property point last
            property real lastScale: 1
            onActiveChanged: if (active) { last = centroid.position; lastScale = 1 }
            onActiveScaleChanged: {
                if (!active || activeScale <= 0) return
                page.zoomAt(centroid.position.x, centroid.position.y, activeScale / lastScale)
                lastScale = activeScale
            }
            onCentroidChanged: {
                if (!active) return
                const p = centroid.position
                page.pan(p.x - last.x, p.y - last.y)
                last = p
            }
        }
        TapHandler { onTapped: page.tools = !page.tools }
    }

    // главный экран поверх — как он будет выглядеть на этих обоях (не нажимается)
    HomeScreen {
        anchors.fill: parent
        enabled: false
        glass: "transparent"
    }

    // кнопки — под строкой состояния, в стороне от строк главного экрана
    Item {
        id: bar
        x: Theme.pageMargin
        y: Theme.statusBarHeight + 10
        width: parent.width - 2 * Theme.pageMargin
        height: 96
        opacity: page.tools ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 160 } }

        component Pill: Rectangle {
            id: pill
            property string text
            property bool accent: false
            signal clicked()
            height: 44
            width: label.implicitWidth + 32
            radius: 22
            color: accent ? Theme.amber : Qt.rgba(0, 0, 0, 0.62)
            border.width: accent ? 0 : 1
            border.color: Qt.rgba(1, 1, 1, 0.16)
            opacity: !enabled ? 0.45 : 1 - 0.3 * pillFlash.level   // отклик — после отпускания (TapFlash)
            TapFlash { id: pillFlash }
            Text {
                id: label
                anchors.centerIn: parent
                text: pill.text
                font.family: Theme.soft
                font.variableAxes: Theme.softAxes
                font.pixelSize: 16
                font.weight: Font.Medium
                color: pill.accent ? "#000000" : Theme.text
            }
            // касание забирает себе: иначе оно доходит и до картинки под кнопкой и прячет кнопки
            TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: { pillFlash.go(); pill.clicked() } }
        }

        Pill { text: Lang.t("Отмена", "Cancel"); enabled: !naomiWallpaper.busy; onClicked: page.backRequested() }
        Pill {
            anchors.horizontalCenter: parent.horizontalCenter
            text: Lang.t("Сбросить", "Reset")
            enabled: !naomiWallpaper.busy && (page.zoom !== 1 || page.cx !== 0.5 || page.cy !== 0.5)
            onClicked: page.reset()
        }
        Pill {
            anchors.right: parent.right
            accent: true
            text: naomiWallpaper.busy ? Lang.t("Режу…", "Cropping…") : Lang.t("Готово", "Done")
            enabled: page.ready && !naomiWallpaper.busy
            onClicked: {
                page.failed = false
                naomiWallpaper.apply(page.file, page.cx, page.cy, page.zoom,
                                     Math.round(page.width * naomiDensity), Math.round(page.height * naomiDensity))
            }
        }
        Rectangle {
            y: 54
            anchors.horizontalCenter: parent.horizontalCenter
            width: hint.implicitWidth + 24
            height: 30
            radius: 15
            color: Qt.rgba(0, 0, 0, 0.62)
            Text {
                id: hint
                anchors.centerIn: parent
                text: page.failed ? Lang.t("не вышло — картинка не читается", "failed — the picture cannot be read")
                    : pic.status === Image.Error ? Lang.t("картинка не открылась", "the picture did not open")
                    : "×" + Lang.num(page.zoom, 1) + (page.sharp < 0.6 ? Lang.t(" · картинка мелкая, будет мягкой", " · small picture, will look soft") : Lang.t(" · палец двигает, два — увеличивают", " · one finger moves, two zoom"))
                font.family: Theme.soft
                font.variableAxes: Theme.softAxes
                font.pixelSize: 13
                color: page.failed || pic.status === Image.Error ? Theme.bad : page.sharp < 0.6 ? Theme.amber : Theme.muted
            }
        }
    }

    Connections {
        target: naomiWallpaper
        enabled: page.active
        function onApplied(ok) {
            if (ok) page.backRequested()
            else page.failed = true
        }
    }
}
