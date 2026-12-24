// Настройки стола Nura. Экран, обои, без дока, мышь, геймпад.
import QtQuick
import Naomi.Ui as Ui
import QtCore
import ".."

DeskWindow {
    id: sw
    tool: true
    property var cfg                         // Settings мыши (Desktop.qml)
    property var screen                      // Settings экрана (Desktop.qml)
    property var pad                         // Settings геймпада (Desktop.qml)
    property Item desk
    property string page: "screen"           // screen, wall, lock, mouse, more, pad
    // панель слева: ширина — от sideMin до sideMax, раздел справа всегда pageW (как было: окно 880 при панели 170)
    readonly property int sideMin: 140
    readonly property int sideMax: 340
    readonly property int pageW: 710
    Settings {
        id: place
        location: StandardPaths.writableLocation(StandardPaths.ConfigLocation) + "/naomi/desktop/windows.conf"
        category: "settings"
        property int side: 190
        property int height: 640
    }
    property real sideW: Math.max(sideMin, Math.min(sideMax, place.side))
    // высота — не ниже панели слева (она влезает целиком) и не выше стола: открывается на 24 ниже панели, снизу — 12.
    // Стол стал ниже (окно Mac) — окно ниже, своё число в файле остаётся
    readonly property real minH: barH + 16 + nav.usedHeight + 16
    readonly property real maxH: area ? area.height - 36 : 900
    width: sideW + pageW
    height: Math.max(minH, Math.min(maxH, place.height))

    barContent: Text {
        x: 22
        height: sw.barH
        verticalAlignment: Text.AlignVCenter
        text: Ui.Lang.t("НАСТРОЙКИ", "SETTINGS")
        font.family: DeskStyle.mono
        font.pixelSize: DeskStyle.caps
        font.weight: Font.Medium
        font.letterSpacing: DeskStyle.caps * 0.2
        color: DeskStyle.amber
    }

    // ---------- наборы и подписи (общие для «Мыши» и «Подробно») ----------
    // «Обычно» — как было до настроек (приставка без сообщения Mouse ведёт себя так же)
    readonly property var presets: [
        { id: "tochno", name: Ui.Lang.t("Точно", "Precise"), speed: 35, lines: 2, soft: 100, smooth: true, accel: 0, wheelAccel: false },
        { id: "obychno", name: Ui.Lang.t("Обычно", "Normal"), speed: 50, lines: 3, soft: 130, smooth: true, accel: 1, wheelAccel: false },
        { id: "bystro", name: Ui.Lang.t("Быстро", "Fast"), speed: 70, lines: 5, soft: 200, smooth: true, accel: 2, wheelAccel: true }]
    readonly property string preset: {
        const c = cfg
        for (const p of presets)
            if (c.speed === p.speed && c.lines === p.lines && c.soft === p.soft && c.smooth === p.smooth
                    && c.accel === p.accel && c.wheelAccel === p.wheelAccel)
                return p.id
        return "svoe"
    }
    readonly property string presetName: preset === "svoe" ? Ui.Lang.t("Своё", "Custom") : presets.find(p => p.id === preset).name
    function applyPreset(id) {
        const p = presets.find(o => o.id === id)
        if (!p)
            return
        cfg.speed = p.speed; cfg.lines = p.lines; cfg.soft = p.soft
        cfg.smooth = p.smooth; cfg.accel = p.accel; cfg.wheelAccel = p.wheelAccel
    }
    function presetLines(p) {
        return [p.speed + Ui.Lang.t(" % · ", "% · ") + p.lines + Ui.Lang.t(" стр", " lines"),
                Ui.Lang.t("мягкость ", "softness ") + p.soft + Ui.Lang.t(" мс", " ms"),
                p.accel === 0 ? Ui.Lang.t("без ускорения", "no acceleration") : p.accel === 1 ? Ui.Lang.t("ускорение мягкое", "soft acceleration")
                              : Ui.Lang.t("сильное + разгон", "strong + boost")]
    }
    function linesWord(n) {
        return Ui.Lang.n(n, "строка", "строки", "строк", "line", "lines")
    }
    function softWord(ms) {
        return ms < 110 ? Ui.Lang.t("почти сразу", "almost instant") : ms <= 220 ? Ui.Lang.t("мягко", "soft") : Ui.Lang.t("очень плавно", "very smooth")
    }
    function accelName(a) {
        return a === 0 ? Ui.Lang.t("без ускорения", "no acceleration") : a === 1 ? Ui.Lang.t("ускорение мягкое", "soft acceleration")
                       : Ui.Lang.t("ускорение сильное", "strong acceleration")
    }
    function accelWord(a) {
        return a === 0 ? Ui.Lang.t("выкл: курсор идёт ровно за рукой", "off: the cursor follows the hand exactly")
             : a === 1 ? Ui.Lang.t("мягкое: быстрое движение уносит дальше", "soft: a fast move carries farther")
             : Ui.Lang.t("сильное: рывок рукой — через весь стол", "strong: one flick crosses the whole desktop")
    }
    function hint() {
        return cfg.natural ? Ui.Lang.t("колесо к себе — страница вверх, как пальцем по экрану", "wheel toward you — the page goes up, like a finger on a screen")
                           : Ui.Lang.t("колесо к себе — страница вниз", "wheel toward you — the page goes down")
    }
    // как у приставки (pi/dock/input.cpp, main.cpp): ускорение от скорости руки (отсчётов мыши в мс) и множитель скорости
    function gain(v, accel) {
        if (accel === 0)
            return 1
        const t = Math.max(0, Math.min(1, (v - 0.3) / 2.7))
        return 1 + (accel === 2 ? 3 : 1.5) * t * t * (3 - 2 * t)
    }
    function speedFactor(speed) { return Math.pow(2, (speed - 50) / 33.3) }

    // ---------- экран: как считает приставка (pi/dock/main.cpp, deskFor) ----------
    // монитор — что она назвала (сейчас или в прошлый раз); не называла — 2560 × 1440, 60 Гц (как у пользователя)
    readonly property var monitor: {
        const live = naomiStream.monitor
        if (live && live.w)
            return live
        try {
            const m = JSON.parse(screen.monitor)
            if (m && m.w)
                return m
        } catch (e) {}
        return { name: "", port: "", w: 2560, h: 1440, hz: 60, rates: [60] }
    }
    readonly property bool monitorKnown: monitor.port !== ""
    readonly property bool docked: naomiStream.connected && naomiStream.viewers.indexOf("pi") >= 0
    readonly property var sizes: [1280, 1440, 1600, 1800, 2048]
    readonly property var sharpShare: [0.75, 0.84375, 0.9375, 1]
    readonly property var sharpNames: [Ui.Lang.t("Лёгкая", "Light"), Ui.Lang.t("Средняя", "Medium"), Ui.Lang.t("Чёткая", "Sharp"),
                                       Ui.Lang.t("Родная", "Native")]
    function deskH(w) { return Math.max(720, Math.min(1280, Math.round(w * monitor.h / monitor.w / 4) * 4)) }
    function frameOf(sharp) { return Math.min(2560, Math.round(monitor.w * sharpShare[sharp])) }
    function sharpOk(w, sharp) { const k = frameOf(sharp) / w; return k >= 1 && k <= 2 }
    function scaleOf(w, sharp) { return Math.min(Math.max(1, Math.min(2, frameOf(sharp) / w)), 1600 / deskH(w)) }
    function frameSize(w, sharp) {   // как у телефона (StreamService::Worker::resizeDesktop): чётные
        // кодеру Iris годится только ширина, кратная 256: служба берёт ближайшую (1920 и 2160 → 2048, 2400 → 2304)
        const want = Math.round(w * Math.round(scaleOf(w, sharp) * 1000) / 1000)
        const snapped = Math.max(1280, Math.min(2560, Math.floor((want + 128) / 256) * 256))
        const k = Math.max(1000, Math.min(2000, Math.round(snapped * 1000 / w))) / 1000
        return [Math.round(w * k / 2) * 2, Math.round(deskH(w) * k / 2) * 2]
    }
    function pct(w) { return Math.round(monitor.w / w * 100) }
    function comma(v, digits) { const s = (+v.toFixed(digits)).toString(); return Ui.Lang.en ? s : s.replace(".", ",") }
    // замер 14 декабря 2026 на Nothing Phone (1) (docs/DESKTOP.md, «Задержка и пропуски по кабелю»): стол 1600 точек,
    // монитор 75 Гц, кабель — по ширине кадра. Листание браузера и кадр 2304 на этом телефоне не мерены
    readonly property var measured: ({
        2048: { enc: Ui.Lang.num(8.8, 1), lat: "34" }, 2560: { enc: "13", lat: Ui.Lang.num(48.5, 1) } })
    // частоты монитора — целыми, без повторов (59,95 и 60,00 — одна); кино-режимы ниже 48 — прочь
    readonly property var rates: {
        const out = []
        for (const r of (monitor.rates || [monitor.hz])) {
            const v = Math.round(r)
            if (v >= 48 && out.indexOf(v) < 0)
                out.push(v)
        }
        return out.length ? out.sort((a, b) => a - b) : [60]
    }
    function hzWord(hz) {
        return hz <= 60 ? Ui.Lang.t("браузер рисует 60 к/с — с 60 Гц листание и видео ровные", "the browser draws 60 fps — at 60 Hz scrolling and video are even")
                        : Ui.Lang.t("курсор и окна глаже, но браузер рисует 60 к/с — часть обновлений повтор", "cursor and windows are smoother, but the browser draws 60 fps — some refreshes repeat")
    }
    function minutesWord(s) { return s >= 3600 ? s / 3600 + Ui.Lang.t(" ч", " h") : s / 60 + Ui.Lang.t(" мин", " min") }
    function sleepWord(s, dim) {   // без дока, без дела: сон или приглушение
        return s === 0 ? (dim ? Ui.Lang.t("не тускнеет", "never dims") : Ui.Lang.t("не спит", "never sleeps"))
                       : (dim ? Ui.Lang.t("тусклее через ", "dims after ") : Ui.Lang.t("сон через ", "sleeps after ")) + minutesWord(s)
    }

    // ---------- разделы ----------
    // Разделы — по требованию: открытый создаётся сразу, остальные — фоном по частям, когда стол в покое (или сразу,
    // если в раздел зашли раньше). Было — все пять при открытии окна: 111 мс в потоке интерфейса, стол стоял (прогон
    // стола 19 ноября 2026, docs/DESKTOP.md, «Прогон стола»)
    readonly property var loaders: ({ screen: screenLoad, wall: wallLoad, lock: lockLoad, mouse: mouseLoad, more: moreLoad,
                                      pad: padLoad })
    readonly property var pageFiles: ({ screen: "ScreenPage.qml", wall: "WallPage.qml", lock: "LockPage.qml",
                                        mouse: "MousePage.qml", more: "MouseMorePage.qml", pad: "GamepadPage.qml" })
    readonly property Item current: loaders[page] ? loaders[page].item : null
    property var loaded: ({})
    property int loadedCount: 0
    function loadPage(name) {   // sw — начальным свойством: он есть до первых привязок раздела
        if (loaded[name])
            return
        loaded[name] = true
        ++loadedCount
        loaders[name].setSource(Qt.resolvedUrl(pageFiles[name]), { sw: sw })
    }
    onPageChanged: {
        scroller.contentY = 0
        loadPage(page)
    }
    Component.onCompleted: loadPage(page)
    Timer {   // остальные разделы — когда окно появилось и стол в покое: фоном, по частям (asynchronous)
        interval: 600
        running: sw.shown && sw.loadedCount < Object.keys(sw.loaders).length
        repeat: true
        onTriggered: if (naomiDesk.idleMs() > 300) for (const n in sw.loaders) sw.loadPage(n)
    }
    Item {
        anchors.fill: parent
        Item {
            id: side
            width: sw.sideW
            height: parent.height
            Rectangle {   // черта; пока её тянут — ярче
                x: parent.width - 1; width: 1; height: parent.height
                color: DeskStyle.amberA(divider.pressed ? 0.36 : DeskStyle.line)
            }
            NavScale {
                id: nav
                x: 12; y: 16
                width: parent.width - 24
                page: sw.page
                onPick: (id) => sw.page = id
            }
        }
        MouseArea {   // черту тянут: 4 точки по обе стороны; шире — пока раздел справа влезает в стол
            id: divider
            x: side.width - 5
            width: 9
            height: parent.height
            z: 1
            cursorShape: Qt.SplitHCursor
            property real from
            property real start
            onPressed: (m) => {
                from = mapToItem(sw.parent, m.x, 0).x
                start = sw.sideW
            }
            onPositionChanged: (m) => {
                if (!pressed)
                    return
                const room = sw.area ? sw.area.width - sw.x - sw.pageW : sw.sideMax
                const w = start + mapToItem(sw.parent, m.x, 0).x - from
                sw.sideW = Math.round(Math.max(sw.sideMin, Math.min(sw.sideMax, room, w)))
            }
            onReleased: place.side = sw.sideW
        }
        MouseArea {   // колесо над разделом, который выше окна (поле проверки колесо забирает себе)
            x: side.width
            width: parent.width - x
            height: parent.height
            acceptedButtons: Qt.NoButton
            onWheel: (e) => {
                const d = e.pixelDelta.y !== 0 ? e.pixelDelta.y : e.angleDelta.y / 120 * 100
                scroller.contentY = Math.max(0, Math.min(scroller.contentHeight - scroller.height, scroller.contentY - d))
            }
        }
        Flickable {
            boundsBehavior: Flickable.StopAtBounds   // без штатного отскока Qt (правило владельца)
            id: scroller
            x: side.width
            width: parent.width - x
            height: parent.height
            clip: contentHeight > height
            interactive: false
            contentHeight: 22 + (sw.current ? sw.current.implicitHeight : 0) + 26
            // окно выше или раздел короче — не оставаться прокрученным за конец
            function fit() { contentY = Math.max(0, Math.min(contentY, contentHeight - height)) }
            onHeightChanged: fit()
            onContentHeightChanged: fit()
            Item {
                x: 26; y: 22
                width: scroller.width - 52
                // открытый раздел — сразу; зашли в тот, что собирается фоном, — досоздать сразу (asynchronous → false)
                Loader { id: screenLoad; width: parent.width; visible: sw.page === "screen"; asynchronous: !visible }
                Loader { id: wallLoad; width: parent.width; visible: sw.page === "wall"; asynchronous: !visible }
                Loader { id: lockLoad; width: parent.width; visible: sw.page === "lock"; asynchronous: !visible }
                Loader { id: mouseLoad; width: parent.width; visible: sw.page === "mouse"; asynchronous: !visible }
                Loader { id: moreLoad; width: parent.width; visible: sw.page === "more"; asynchronous: !visible }
                Loader { id: padLoad; width: parent.width; visible: sw.page === "pad"; asynchronous: !visible }
            }
        }
        ThreadBar {   // «Нить» у правого края; снизу — мимо скругления угла окна
            x: parent.width - width - 2
            y: 6
            height: parent.height - 6 - 18
            flick: scroller
        }
    }
    EdgeGrip {   // нижний край — высота окна (курсор ↕); пишется сразу: запись в файл Settings копит сам
        sy: 1
        cursorShape: Qt.SizeVerCursor
        property real start
        property real from
        onPressed: (m) => {
            sw.activate()
            start = sw.height
            from = mapToItem(sw.parent, m.x, m.y).y
        }
        onPositionChanged: (m) => {
            if (pressed)
                place.height = Math.round(Math.max(sw.minH, Math.min(sw.maxH, start + mapToItem(sw.parent, m.x, m.y).y - from)))
        }
    }
}
