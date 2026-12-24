// НаомиФон — оболочка: главный экран, программы, строка состояния, HUD (шторки нет — убрана 2 декабря 2026). Экрана блокировки нет (решение
// пользователя, 12 ноября 2026): включили экран — главный; AOD — он же, притушенный (AodScreen).
// Слои снизу вверх: обои → главный экран → программа → строка состояния и зоны жестов → HUD → AOD.
// Программа — страница оболочки («Настройки», экраны проекта студии — "screen:<id>", ProjectPage) или окно
// отдельного процесса («Наоми», «Заметки»)
// (Wayland-клиент, Main.qml → addWindow). Жесты: снизу вверх — домой (программа уменьшается за пальцем;
// процесс остаётся жить); от левого края — назад (сначала клавиатура, потом back() страницы — её лист или
// раздел, потом закрыть программу).
// Клавиатура (Keyboard.qml) выезжает, когда поле ввода просит её (naomiKeyboard); окно программы на это
// время становится ниже. Кнопка питания гасит экран (C++: naomiPower); с AOD поверх всего — AodScreen, переход в
// него и обратно — aodAmount (см. там). Без AOD экран затухает в чёрный (blackout), под чёрным оболочка уходит на
// главный (программа живёт дальше, как после «домой»), и только потом панель выключается; включили — главный
// проявляется из чёрного.
import QtQuick
import QtQuick.Effects
import QtCore
import QtWayland.Compositor
import Naomi.Ui
import Naomi.Screens

Item {
    id: root

    property string app: ""                 // открытая программа; "" — главный экран
    property string settingsSection: ""     // раздел «Настроек» ("wifi", "bluetooth"), пока их страница ещё создаётся
    // Программа над главным — Naomi.Ui Axis (переходы Попка Студио для 7″, docs/SHELL.md «Переходы»):
    // 0 — главный, 1 — программа. Открыть — раскрытием из значка (appReveal, ниже; до 8 декабря 2026 — вбок, как
    // раздел внутри «Настроек»); «назад» без жеста — вбок, как назад из галереи (0,26 с по оставшемуся,
    // обратно — 0,16 с; сдвиг 28 dp ≈ 30 px платы); «домой» снизу вверх — по вертикали, как уход на циферблат
    // (0,38 с, 37 dp). Вид выбирается в начале перехода (useAxis)
    Axis { id: appAx; dir: -1; shift: 28; onSettled: (at) => root.appSettled(at) }
    property bool appAxisY: false           // переход закрытия с эффектом жеста «домой» («Дыхание» и размытие)
    property bool appFxSide: false          // он же вбок — для жеста «назад»: программа уходит вправо, за пальцем
    // Открытие программы с главного экрана — «Круг с мягким краем» (выбор владельца из макетов 8 декабря 2026,
    // docs/mockups/open-mockups.html, №4; 0,42 с): программа «разливается» из своего значка — видна внутри круга
    // с размытым краем (Naomi.Ui Reveal), круг растёт до всего экрана; чёткой границы на экране нет. Главный под
    // ней стоит на месте, гаснет (к 80 % хода — совсем: у «Настроек» фон прозрачный, главный сквозь них был бы
    // виден до конца и пропадал бы скачком) и размывается (если в «Темах» размытие включено). Откуда растёт —
    // revealAt: центр кнопки программы (HomeScreen.iconCenter); нет кнопки (открыли по шине, экран проекта) —
    // из середины экрана. Радиус: от половины кнопки до 1,7 пути до дальнего угла (край круга — 40 % радиуса)
    property bool appReveal: false
    property point revealAt: Qt.point(width / 2, height / 2)
    readonly property real revealE: appAx.progress
    readonly property bool revealRun: appReveal && revealE > 0 && revealE < 1
    readonly property real revealFar: Math.hypot(Math.max(revealAt.x, width - revealAt.x), Math.max(revealAt.y, height - revealAt.y))
    readonly property real revealRadius: 35 + (1.7 * revealFar - 35) * revealE
    readonly property bool revealBlurOn: Theme.look.homeBlur !== 0
    // слои размытия главного для открытия готовятся, пока палец ещё лежит на кнопке (как homePrep у жестов)
    readonly property bool openPrep: app === "" && home.pressed > 0
    readonly property bool revealLayers: revealBlurOn && (revealRun || openPrep)
    // Переход жеста «домой» (по вертикали) — «Дыхание» с подъёмом (решение владельца 2 декабря 2026; «Карточка» и
    // прежний сдвиг убраны, выбора в «Темах» больше нет): программа тает за первую половину хода, уменьшаясь на 3 %
    // и поднимаясь на 24 точки — в ту же сторону, куда идёт палец; главный экран проявляется
    // на месте. Палец ведёт appAx.progress (1 — программа, 0 — главный). Жест «назад» от левого края закрывает
    // программу тем же эффектом, только уходит она не вверх, а вправо — за пальцем (appFxSide; просьба владельца
    // 8 декабря 2026, у всех программ). Открытие и закрытие без жеста — через Axis.
    readonly property bool homeFx: appAxisY
    readonly property real homeC: 1 - appAx.progress                       // ход закрытия
    function part(v, from, len) { return Math.max(0, Math.min(1, (v - from) / len)) }
    readonly property real homeOut: part(homeC, 0, 0.5)                    // уход программы
    readonly property real homeIn: part(homeC, 0.37, 0.63)                 // приход главного
    // Размытие в этом переходе — на пробу (просьба владельца 2 декабря 2026: все десять вариантов из макетов на
    // телефон, выберет руками; «Настройки» → «Темы» → «Размытие», Theme.look.homeBlur). Набор:
    // [размытие уходящего, dp; с какой доли его ухода; размытие приходящего, dp; до какой доли прихода держать;
    //  до какой прозрачности тает уходящий (0 — до конца)]. Слой и эффект включаются только на время перехода.
    readonly property var blurSets: [[0, 0, 0, 0, 0],
        [6, 0.4, 6, 0, 0], [6, 0, 6, 0, 0], [12, 0.4, 12, 0, 0], [12, 0, 12, 0, 0], [24, 0.25, 24, 0, 0],
        [12, 0.3, 0, 0, 0], [0, 0, 12, 0, 0], [6, 0.4, 18, 0, 0], [10, 0.4, 14, 0.6, 0], [24, 0, 12, 0, 0.35]]
    readonly property var blurSet: blurSets[Theme.look.homeBlur] ?? blurSets[0]
    readonly property bool blurRun: homeFx && homeC > 0 && homeC < 1
    // Слои размытия готовятся заранее — с касания нижней полосы (homePrep), а не в первом кадре жеста. Включение
    // трёх слоёв (обои, главный, программа) — это создание эффектов и памяти под них: 26–41 мс, 3–5 кадров стоят,
    // потом картинка догоняет палец рывком (замер 7 декабря 2026, docs/SMOOTH.md). Пока палец до порога жеста,
    // ничего не движется — замирания не видно. Без размытия (blurSet 0) слоёв нет и готовить нечего
    readonly property bool homePrep: app !== "" && (homeTouch.active || homeDrag.active || backCloses && backTouch.active && backTouch.flat)
    // жест «назад» от левого края сейчас закроет саму программу (не клавиатуру, не лист и не раздел внутри неё) —
    // тогда слои готовятся и с касания края
    readonly property bool backCloses: app !== "" && !keyboardUp && !(appPage && appPage.backKind && appPage.backKind() !== "")
    readonly property bool blurLayers: (blurRun || homePrep)
    readonly property real appBlur: blurRun ? blurSet[0] * part(homeOut, blurSet[1], 1 - blurSet[1]) : 0     // dp
    readonly property real homeBlur: revealRun ? 10 * revealE
                                     : blurRun ? blurSet[2] * (1 - part(homeIn, blurSet[3], 1 - blurSet[3])) : 0
    readonly property real appOpacity: appReveal ? part(revealE, 0, 0.1) : !homeFx ? appAx.newAlpha
                                       : blurSet[4] > 0 ? (homeOut >= 1 ? 0 : 1 - (1 - blurSet[4]) * homeOut) : 1 - homeOut
    readonly property real appScale: appReveal ? 1 : homeFx ? 1 - 0.03 * homeOut : appAx.newScale
    readonly property real appDx: appReveal ? 0 : homeFx ? (appFxSide ? 24 * homeOut : 0) : appAx.newDelta
    readonly property real appDy: homeFx ? (appFxSide ? 0 : -24 * homeOut) : 0
    readonly property real homeOpacity: appReveal ? 1 - part(revealE, 0, 0.8) : !homeFx ? appAx.oldAlpha : blurSet[3] > 0 ? Math.min(1, homeIn * 1.4) : homeIn
    // При уходе с программы (и «назад», и «домой») главный экран не едет и не растёт — только проявляется: кнопка
    // «Настройки» стоит на месте, как часы и батарея в строке состояния (просьба владельца 2 декабря 2026; прежде
    // «назад» вёл его сбоку, «домой» — с 103 %). Сдвигается он только при открытии программы (appAx.forward)
    readonly property real homeDx: !appReveal && !homeFx && appAx.forward ? appAx.oldDelta : 0
    property bool hudOn: false              // HUD разработчика — включается в «Настройки» → «Система»
    property date now: new Date()

    // программы — отдельные процессы: «Браузер» (apps/web, docs/WEB.md)
    readonly property var external: ["web",
    ]
    // страница открытой программы-страницы («Настройки», экран проекта) — ей жест «назад» (backKind …)
    readonly property var appPage: app === "settings" ? settingsLoader.item : app === "gallery" ? galleryLoader.item
                                 : app === "camera" ? cameraLoader.item : appLoader.item
    property bool cameraUsed: false         // «Камеру» открывали: страница живёт дальше, сама камера — только пока открыта
    property bool galleryUsed: false        // «Галерею» открывали: её страница создана и живёт дальше, как «Настройки»

    // Проект студии NaomiPhone (naomiProject, docs/SHELL.md «Проект студии»): первый экран — главный (у проектов,
    // сделанных, пока была блокировка, первый был ею — тогда главный — их main); нет проекта — свои экраны. Шторка
    // тянется, только если на главном проекта есть её слой. Load студии меняет файл — экраны меняются сразу
    readonly property var project: naomiProject.loaded ? naomiProject.data : null
    readonly property var projectScreens: project && project.screens ? project.screens : []
    readonly property var projectHome: (project && project.main ? projectScreens.find(s => s.id === project.main) : null)
                                       ?? (projectScreens.length ? projectScreens[0] : null)
    // AOD проекта: его экран Always On (ready "aod"), нет — главный, притушенный (AodScreen)
    readonly property var projectAod: projectScreens.find(s => s.ready === "aod") ?? null
    // Обои проекта (System → Wallpaper студии; Naomi.Screens Wallpaper) — под главным: стоят на месте, пока над ним
    // открывается программа; в AOD (wall.aod, по умолчанию да) — притушенные, ещё темнее слоёв; иначе гаснут.
    // Картинки проекта — рядом с его файлом, в assets/
    readonly property var wall: {
        const w = project && project.functions ? project.functions.wallpaper : null
        return w && w.on && w.file ? w : null
    }
    readonly property bool wallHome: wall !== null && projectHome !== null
    readonly property bool wallAod: wall !== null && wall.aod !== false
    // Свои обои главного («Настройки» → «Темы» → «Обои», naomiWallpaper — wallpaper_store.h): готовая вырезка под
    // размер экрана. Показываются, когда у проекта студии своих обоев нет. В AOD гаснут (экран AMOLED: чёрное не
    // светится и не выгорает); под открытой программой не рисуются вовсе.
    readonly property bool ownWall: !wallHome && naomiWallpaper.current.toString() !== ""
    readonly property string assetBase: "file://" + naomiProject.path.replace(/[^\/]*$/, "") + "assets/"
    readonly property bool shadeAllowed: project === null
                                         || (projectHome !== null && projectHome.layers.some(l => l.type === "shade" && !l.hidden))
    // Экран проекта по ссылке слоя (с главного): поверх главного, как программа ("screen:<id>", ProjectPage);
    // экран программы проекта (его строка ведёт туда) — сама программа телефона
    function openScreen(id) {
        const apps = project && project.apps ? project.apps : []
        const a = apps.find(x => x.to === id)
        if (a && a.id) openApp(a.id)
        else if (projectScreens.some(s => s.id === id)) openApp("screen:" + id)
    }
    onProjectChanged: {
        if (project === null && app.startsWith("screen:")) closeApp()
        applyFunctions()
    }

    // Функции System проекта (Always On, кнопка питания, Wi-Fi, Bluetooth, клавиатура) — настройки телефона. Только
    // те, что заданы в проекте (в студии их меняли руками: project.functions[id], лишь тронутые поля); остальные —
    // как на телефоне. Load (studio.loaded новый, без live) ставит все заданные; Live и перезапуск оболочки — только
    // изменившиеся с прошлого раза (studio.ini): что поменяли на самом телефоне, остаётся до новой правки в студии
    Settings {
        id: applied
        location: StandardPaths.writableLocation(StandardPaths.GenericConfigLocation) + "/naomi/studio.ini"
        category: "applied"
        property string functions: ""     // функции проекта, поставленные в прошлый раз (JSON)
        property string load: ""          // studio.loaded того Load
    }
    function applyFunctions() {
        if (!project || !naomiPhone.available) return   // (служба железа ещё не ответила — когда ответит)
        const fns = project.functions || {}
        const meta = project.studio || {}
        let before = {}
        try { before = applied.functions ? JSON.parse(applied.functions) : {} } catch (e) {}
        const freshLoad = !meta.live && (meta.loaded || "") !== applied.load
        for (const id of ["aod", "power", "wifi", "bt", "keyboard"]) {
            const f = fns[id]
            if (f === undefined || f === null) continue
            if (!freshLoad && JSON.stringify(f) === JSON.stringify(before[id])) continue
            applyFunction(id, f)
        }
        applied.functions = JSON.stringify(fns)
        if (!meta.live) applied.load = meta.loaded || ""
    }
    function applyFunction(id, f) {
        console.info("naomi: функция проекта", id, JSON.stringify(f))
        if (id === "aod") {
            if ("on" in f) naomiPower.aod = !!f.on
            if ("deep" in f) naomiPower.aodDeep = !!f.deep
            if ("after" in f) naomiPower.screenTimeout = f.after
        } else if (id === "power") {
            naomiPower.powerKey = f.on === false ? "none" : (f.act || "lock")
        } else if (id === "wifi") {
            if ("on" in f && !!f.on !== naomiPhone.wifi.enabled) naomiPhone.wifi.call("SetEnabled", [!!f.on])
        } else if (id === "bt") {
            if ("on" in f && !!f.on !== naomiPhone.bluetooth.powered) naomiPhone.bluetooth.call("SetPowered", [!!f.on])
        } else if (id === "keyboard") {
            if (f.langs) keyboard.langs = f.langs
        }
    }

    // окна программ-процессов: имя → { pid, xdgSurface, toplevel }
    property var windows: ({})
    readonly property var appWindow: windows[app] ?? null
    // у программы-процесса открыт свой раздел (заметка в блокноте): заголовок её окна начинается с «‹». Тогда
    // жест «назад» от края оболочка не берёт — касание достаётся окну, и раздел закрывает сама программа
    readonly property bool appOwnsBack: appWindow !== null && appWindow.toplevel.title.startsWith("\u2039")
    // программы во весь экран, и под вырезом камеры: окно — от верхнего края, что попадёт под вырез, программа
    // решает сама. Остальные — под полосой
    readonly property var underCutout: []
    // Программа сама попросила весь экран (naomiApps.Fullscreen по шине: браузер — видео на весь экран, docs/WEB.md,
    // «Видео на весь экран и поворот»): pid → true. Её окно — от верхнего края, строки состояния нет
    property var fullPids: ({})
    readonly property bool appFull: appWindow !== null && fullPids[appWindow.pid] === true
    onAppFullChanged: fitWindow()
    Connections {
        target: naomiApps
        // открыть по шине (org.naomi.Shell.Apps.Open) — только свои программы телефона
        function onOpenRequested(name) {
            if (root.external.includes(name) || ["settings", "gallery", "camera"].includes(name))
                root.openApp(name)
        }
        function onFullscreenRequested(pid, on) {
            const f = Object.assign({}, root.fullPids)
            if (on) f[pid] = true
            else delete f[pid]
            root.fullPids = f
        }
    }
    // верх окна программы: под полосой выреза камеры, край на целом пикселе панели (50 точек — это 137,5
    // пикселя, встаёт на 138); у программ под вырезом и во весь экран — 0
    function appTop(name) {
        return underCutout.includes(name) || name.startsWith("screen:") || (name === app && appFull) ? 0
             : Math.round(Theme.statusBarHeight * naomiDensity) / naomiDensity
    }

    // Размер окна программы — в целых пикселях панели (у программы QT_SCALE_FACTOR = плотность,
    // docs/SHELL.md, «Окна программ»): всё ниже appTop, кроме клавиатуры. Окно оболочки в
    // точках округлено вверх (393 × 851 = 1080,75 × 2340,25 пикселя), поэтому экран — floor.
    function windowSize(name) {
        const d = naomiDensity
        return Qt.size(Math.floor(width * d),
                       Math.floor(height * d) - Math.round(appTop(name) * d) - (keyboardUp ? Math.round(keyboard.height * d) : 0))
    }
    function fitWindow() {
        if (appWindow)
            appWindow.toplevel.sendFullscreen(windowSize(app))
    }

    // Main.qml: новое окно клиента. Программу узнаём по pid процесса.
    function addWindow(toplevel, xdgSurface) {
        const pid = xdgSurface.surface.client.processId
        const name = Object.keys(running).find(n => running[n] === pid)
        if (!name) {
            console.warn("naomi: окно неизвестного процесса", pid)
            return
        }
        toplevel.sendFullscreen(windowSize(name))
        const w = Object.assign({}, windows)
        // Второе окно той же программы (окно выбора файла у браузера) встаёт поверх первого, первое помним под ним:
        // раньше второе окно затирало первое, и после его закрытия программа оставалась на заставке (3 декабря 2026)
        const under = w[name]
        w[name] = { pid: pid, xdgSurface: xdgSurface, toplevel: toplevel,
                    below: under && under.pid === pid && under.xdgSurface && under.xdgSurface.surface ? under : null }
        windows = w
    }
    function removeWindow(name) {
        const w = Object.assign({}, windows)
        const below = w[name] ? w[name].below : null
        if (below && below.xdgSurface && below.xdgSurface.surface) {   // закрылось верхнее окно — снова первое
            w[name] = below
            windows = w
            return
        }
        delete w[name]
        windows = w
        if (app === name)
            closeApp()
    }
    property var running: ({})        // имя → pid запущенных программ

    // Фокус клавиатуры Wayland — только у открытой программы: у кого он есть, та активна. Без него поле
    // программы теряет фокус — курсор не мигает, клавиатура прячется, программа ничего не рисует.
    // Дома и при погасшем экране фокуса нет ни у кого.
    function setAppActive(active) {
        if (active) {
            if (appSurface.visible)
                appSurface.takeFocus()
        } else {
            root.forceActiveFocus()
            naomiApps.releaseFocus()
        }
    }
    Connections {
        target: naomiApps
        function onExited(pid, name, code) {
            if (root.fullPids[pid]) {
                const f = Object.assign({}, root.fullPids)
                delete f[pid]
                root.fullPids = f
            }
            const r = Object.assign({}, root.running)
            delete r[name]
            root.running = r
            root.removeWindow(name)
        }
    }

    // Открыть программу — один путь для всех: готова — сразу переход; нет — переход, когда будет готова.
    // Готова: у процесса («Наоми», «Заметки») уже есть окно с картинкой; страница «Настроек» создана (это
    // делается один раз, в фоне после запуска оболочки, — дальше она живёт, как процесс); страница экрана
    // проекта или заставка программы, которая только запускается, загрузилась (appLoader, в фоне: создание
    // прямо во время анимации стоило пропущенного кадра на каждое открытие).
    function openApp(name, section = "") {
        if (app.startsWith("screen:") && name !== app && appAx.atRest)
            appAx.jump(0)                   // с экрана проекта в программу: переход открытия заново, от главного
        if (name === "settings") {
            settingsSection = section
            if (settingsLoader.item && section !== "")   // на экране — переходом, спрятанные — сразу
                settingsLoader.item.openSection(section, app === "settings")
            // открыли с главного экрана без раздела — всегда с главной страницы «Настроек», а не там, где вышли
            // (просьба владельца, 2 декабря 2026)
            else if (settingsLoader.item && app !== "settings")
                settingsLoader.item.openSection("", false)
        }
        if (name === "gallery") {           // с главного экрана — всегда с сетки, а не с открытого снимка
            galleryUsed = true
            if (galleryLoader.item && app !== "gallery") galleryLoader.item.reset()
        }
        if (name === "camera")
            cameraUsed = true
        if (app === "" || appAx.progress === 0)   // с главного: откуда раскрывать
            revealAt = home.iconCenter(name) ?? Qt.point(width / 2, height / 2)
        if (external.includes(name) && running[name] === undefined) {
            const pid = naomiApps.launch(name)
            if (pid < 0)
                return
            const r = Object.assign({}, running)
            r[name] = pid
            running = r
        }
        app = name
        if (appReady(name))
            startOpen()
    }
    function appReady(name) {
        if (name === "settings")
            return settingsLoader.status === Loader.Ready
        if (name === "gallery")
            return galleryLoader.status === Loader.Ready
        if (name === "camera")
            return cameraLoader.status === Loader.Ready
        return drawn(name) || appLoader.status === Loader.Ready
    }
    function drawn(name) {          // у программы-процесса есть окно с картинкой
        const w = windows[name]
        return w !== undefined && !!w.xdgSurface.surface && w.xdgSurface.surface.hasContent   // (процесс ушёл — поверхности нет)
    }
    // программа стала готова, пока ждали (окно ещё открывается — не трогать)
    function openWhenReady(name) {
        if (app === name && appAx.atRest && appAx.progress === 0)
            startOpen()
    }
    // vertical — эффект жеста «домой»; side — он же, но вбок (жест «назад»)
    // reveal — открытие раскрытием из значка (кривая спокойнее в начале, чем у Axis)
    function useAxis(vertical, fade, side, reveal) {      // только с места: на ходу вид не меняется
        if (!appAx.atRest) return
        appReveal = !!reveal
        appAx.anim.easing.bezierCurve = reveal ? [0.3, 0, 0.1, 1, 1, 1] : [0.2, 0, 0, 1, 1, 1]
        appAxisY = vertical
        appFxSide = !!vertical && !!side
        appAx.fade = !!fade
        appAx.dir = vertical ? 1 : -1
        appAx.shift = vertical ? 37 : 28
    }
    function startOpen() {
        useAxis(false, false, false, true)
        appAx.goTo(1, 420, false)
    }
    // закрыть: жестом (byHome) — с эффектом «домой», вверх или вбок (side — жест «назад»); без жеста (окно
    // программы закрылось само) — просто вбок
    function closeApp(byHome, side) {
        if (app === "")
            return
        setAppActive(false)
        useAxis(!!byHome, false, side)
        appAx.goTo(0, byHome ? 380 : 260, true)
    }
    function appSettled(at) {
        if (at === 0) app = ""
        else setAppActive(true)
    }
    // жест «домой» или «назад» с программы: палец ведёт переход (appAx), отпустили — решает Axis
    function appGestureBegin(side) {
        appAx.finish()                // прошлый переход ещё доезжал — доиграть сразу: новый жест — новый переход
        if (app === "" || appAx.progress < 1) return false
        useAxis(true, false, side)
        setAppActive(false)
        appAx.dragBegin()
        return true
    }
    function appGestureEnd(side, v) {
        if (appAx.decide(v) === 0) closeApp(true, side)
        else appAx.goTo(1, 380, true)
    }

    // часы: обновляем раз в минуту и только при включённом экране или AOD — без лишних кадров
    Timer {
        interval: 1000; repeat: true; triggeredOnStart: true
        running: naomiPower.displayOn || naomiPower.dozing
        onTriggered: {
            const d = new Date()
            if (d.getMinutes() !== root.now.getMinutes() || d.getHours() !== root.now.getHours()
                    || d.getDate() !== root.now.getDate()) {
                root.now = d
                // погода главного: раз в минуту проверить возраст, запрос — только если данным больше 30 минут
                // (Weather.qml); в AOD не спрашиваем
                if (naomiPower.displayOn) Weather.touch()
            }
        }
    }
    // датчики (naomid): свет — для автояркости, пока горит экран; движение — в AOD со второй ступенью (сдвинули —
    // панель из малого питания, отсчёт заново); экран погашен — датчики стоят
    readonly property bool wantLight: naomiPower.displayOn && naomiPower.autoBrightness
    readonly property bool wantMotion: naomiPower.watchMotion
    function watchSensors() {
        naomiPhone.sensors.call("Watch", [(wantLight ? ["light"] : []).concat(wantMotion ? ["motion"] : [])])
    }
    onWantLightChanged: watchSensors()
    onWantMotionChanged: watchSensors()
    readonly property var motion: naomiPhone.sensors.motion   // счётчик движений службы
    onMotionChanged: naomiPower.moved()
    Component.onCompleted: { watchSensors(); applyFunctions(); Weather.touch() }   // (Load перезапустил оболочку — его функции)
    Connections {
        target: naomiPhone
        function onAvailableChanged() { if (naomiPhone.available) root.watchSensors(), root.applyFunctions() }   // naomid перезапустилась
    }
    Binding { target: naomiPower; property: "ambientLux"; value: naomiPhone.sensors.light }

    // Переход в AOD и обратно: 0 — обычный экран, 1 — AOD; ход ведёт naomiPower на каждом кадре (вместе с
    // яркостью). Главный тускнеет на месте под чёрным поверх всего (AodScreen)
    readonly property real aodAmount: naomiPower.aodAmount

    Connections {
        target: naomiPower
        function onDisplayOnChanged() {
            if (naomiPower.displayOn)
                Weather.touch()
            if (!naomiPower.displayOn)
                root.goHome()
        }
        // гаснет совсем: под чёрным — на главный, его кадр уйдёт на панель до выключения (включат — сразу главный)
        function onBlackoutChanged() {
            if (naomiPower.blackout >= 1)
                root.goHome()
        }
    }
    // на главный сразу, без перехода (экран погас или ушёл в чёрный по пути в AOD): программа живёт дальше
    function goHome() {
        setAppActive(false)
        Qt.inputMethod.hide()
        if (app !== "") {
            appAx.jump(0)
            app = ""
        }
    }

    Item {   // обои главного: размываются в жесте «домой» вместе с кнопками (тем же радиусом, homeBlur)
        anchors.fill: parent
        layer.enabled: (root.blurLayers && root.blurSet[2] > 0 || root.revealLayers) && (root.wallHome || root.ownWall)
        layer.effect: MultiEffect {
            blurEnabled: true
            blurMax: 64
            blur: Math.min(1, root.homeBlur * naomiDensity / 64)
            autoPaddingEnabled: false   // края обоев не тают в прозрачное — размытие берёт крайние пиксели
        }
        Wallpaper {   // обои главного
            anchors.fill: parent
            visible: root.wallHome && opacity > 0
            wall: root.wall
            assetBase: root.assetBase
            opacity: (root.wallAod ? aod.wallIn : 1 - root.aodAmount)
        }
        Image {   // свои обои главного: файл уже размером с экран — ни пересчёта, ни уменьшенных копий
            anchors.fill: parent
            source: root.ownWall ? naomiWallpaper.current : ""
            asynchronous: true
            smooth: true
            visible: root.ownWall && opacity > 0 && !(root.app !== "" && appAx.atRest && appAx.progress === 1)
            opacity: 1 - root.aodAmount
        }
        Rectangle {   // в AOD обои ещё темнее слоёв (часы читаются)
            anchors.fill: parent
            color: Theme.canvas
            visible: root.wallHome && root.wallAod && opacity > 0
            opacity: 0.35 * root.aodAmount
        }
        Rectangle {   // яркость обоев («Темы» → ползунок под обоями, Theme.look.wallBright): чёрный слой, без шейдера
            anchors.fill: parent
            color: "#000000"
            visible: (root.wallHome || root.ownWall) && opacity > 0
                     && !(root.app !== "" && appAx.atRest && appAx.progress === 1)   // под открытой программой не рисуется
            opacity: 1 - Math.max(0.2, Math.min(1, Theme.look.wallBright))
        }
    }
    HomeScreen {
        id: home
        anchors.fill: parent
        // касания — только когда главный сверху: обработчики касаний слоёв не забирают касание себе целиком, и
        // касание по пустому месту экрана проекта доходило до строки программы под ним
        enabled: root.app === ""
        screen: root.projectHome
        projectApps: root.project && root.project.apps ? root.project.apps : []
        now: root.now
        glass: root.wallHome || root.ownWall ? "transparent" : Theme.canvas
        shiftX: aod.shiftX; shiftY: aod.shiftY   // (в AOD — против выгорания)
        backdrop: aod.wallIn                     // (вторая ступень AOD: без панели «Background»)
        visible: root.homeOpacity > 0 || root.homePrep && root.blurSet[2] > 0   // слой готовится и под программой
        opacity: root.homeOpacity
        layer.enabled: root.blurLayers && root.blurSet[2] > 0 || root.revealLayers
        layer.effect: MultiEffect {   // размытие — в пикселях панели: dp × плотность, не больше blurMax
            blurEnabled: true
            blurMax: 64
            blur: Math.min(1, root.homeBlur * naomiDensity / 64)
        }
        transform: Translate { x: root.homeDx }
        onOpen: (name) => root.openApp(name)
        onOpenScreen: (id) => root.openScreen(id)
    }

    // открытие: программа видна в растущем круге с мягким краем вокруг своего значка (appReveal). Слой — свой,
    // отдельный от слоя размытия программы (appLayer): MultiEffect добавляет слою поля под размытие (64 точки) и
    // оставляет их после себя — на общем слое программа в раскрытии рисовалась уменьшенной (8 декабря 2026)
    Item {
        id: appWrap
        anchors.fill: parent
        layer.enabled: root.revealRun
        layer.effect: Reveal { center: root.revealAt; radius: root.revealRadius }
    Item {
        id: appLayer
        anchors.fill: parent
        visible: root.app !== "" && root.appOpacity > 0
        opacity: root.appOpacity
        scale: root.appScale
        layer.enabled: root.blurLayers && root.blurSet[0] > 0
        layer.effect: MultiEffect {
            blurEnabled: true
            blurMax: 64
            blur: Math.min(1, root.appBlur * naomiDensity / 64)
        }
        transform: Translate { x: root.appDx; y: root.appDy }
        // «Настройки» — как программа-процесс: создаются один раз, в фоне после запуска оболочки, и после
        // закрытия не выгружаются, а прячутся (на экране — только пока открыты; спрятанные ничего не опрашивают)
        Loader {
            id: settingsLoader
            anchors.fill: parent
            asynchronous: true
            visible: root.app === "settings"
            sourceComponent: SettingsPage {
                open: root.app === "settings"
                still: root.app === "settings" && appAx.atRest && appAx.progress === 1
                hudOn: root.hudOn
                onHudToggled: root.hudOn = !root.hudOn
                keyboardHeight: keyboard.height * root.keyboardShown
            }
            onLoaded: {
                item.openSection(root.settingsSection, false)
                root.openWhenReady("settings")
            }
        }
        // «Галерея» (GalleryPage) — создаётся при первом открытии и дальше прячется, как «Настройки»
        Loader {
            id: galleryLoader
            anchors.fill: parent
            asynchronous: true
            active: root.galleryUsed
            visible: root.app === "gallery"
            sourceComponent: GalleryPage { open: root.app === "gallery" }
            onLoaded: root.openWhenReady("gallery")
        }
        // «Камера» на экране — экран сам по таймеру не гаснет (просьба владельца 6 декабря 2026; кнопка гасит)
        Binding {
            target: naomiPower
            property: "keepAwake"
            value: root.app === "camera"
        }
        // «Камера» (CameraPage, docs/CAMERA.md) — так же; датчик включён, только пока она на экране и экран горит
        Loader {
            id: cameraLoader
            anchors.fill: parent
            asynchronous: true
            active: root.cameraUsed
            visible: root.app === "camera"
            sourceComponent: CameraPage {
                open: root.app === "camera" && naomiPower.displayOn
                onOpenGallery: root.openApp("gallery")
            }
            onLoaded: root.openWhenReady("camera")
        }
        // страница экрана проекта или заставка программы-процесса — только пока у той нет картинки (запускается)
        Loader {
            id: appLoader
            anchors.fill: parent
            active: root.app !== "" && root.app !== "settings" && root.app !== "gallery" && root.app !== "camera" && !root.drawn(root.app)
            asynchronous: true
            sourceComponent: root.app.startsWith("screen:") ? projectPage : appSplash
            onLoaded: root.openWhenReady(root.app)
        }
        // окно программы-процесса поверх её заставки; касания и клавиатура — ему. Размер — по буферу
        // программы в её пикселях, на экран — уменьшено в плотность раз: изображение 1:1, а координаты
        // внутри элемента и есть координаты окна программы. Касания Qt отдаёт программе как есть, не
        // пересчитывая (мышь — пересчитывая); при размере в точках палец попадал в 2,75 раза ближе к углу.
        ShellSurfaceItem {
            id: appSurface
            visible: root.appWindow !== null && surface !== null && surface.hasContent
            shellSurface: root.appWindow ? root.appWindow.xdgSurface : null
            // экран погашен — новые кадры программы не берём: оболочке нечего перерисовывать (Main.qml, WaylandOutput)
            bufferLocked: !naomiPower.displayOn
            // xdg-интеграция Qt ставит окно «на весь экран» в угол вывода (0, 0) — двигаем пустышку,
            // а место окна задаёт оболочка
            moveItem: Item {}
            y: root.appTop(root.app)
            width: surface ? surface.destinationSize.width : 0
            height: surface ? surface.destinationSize.height : 0
            scale: 1 / naomiDensity
            transformOrigin: Item.TopLeft
            onSurfaceDestroyed: root.removeWindow(root.app)
            onVisibleChanged: if (visible) root.setAppActive(true)
        }
    }
    }
    // заставка, пока программа запускается и не нарисовала первый кадр (потом её нет — appLoader: в переходах окно
    // программы полупрозрачно, и надпись заставки проступала сквозь него)
    Component {
        id: appSplash
        Rectangle {
            color: Theme.canvas
            Spinner { anchors.centerIn: parent }   // крутилка по центру, без надписи (просьба пользователя)
        }
    }
    Component {
        id: projectPage
        ProjectPage {
            project: root.project
            first: root.app.startsWith("screen:") ? root.app.slice(7) : ""
            now: root.now
            onOpenApp: (name) => root.openApp(name)
        }
    }

    // клавиатура оболочки — для её собственных полей («Настройки»); у программ-процессов клавиатура своя, в их
    // окне (Naomi.Ui: KeyboardPanel, docs/KEYBOARD.md) — оболочка их окна под клавиатуру не сжимает
    readonly property bool keyboardUp: naomiKeyboard !== null && naomiKeyboard.visible && naomiPower.displayOn
    property real keyboardShown: keyboardUp ? 1 : 0
    Behavior on keyboardShown {
        NumberAnimation { duration: root.keyboardUp ? keyboard.openMs : keyboard.closeMs; easing.type: Theme.easing }
    }
    onKeyboardUpChanged: {
        naomiKeyboard.setRect(0, keyboardUp ? height - keyboard.height : height, width, keyboardUp ? keyboard.height : 0)
        fitWindow()
    }
    Item {   // клавиатура оболочки — в тех же переходах, что и её страница (appLayer): ездит с ней одним окном
        anchors.fill: parent
        visible: root.app === "" ? root.keyboardUp : appLayer.visible
        opacity: root.app === "" ? 1 : appLayer.opacity
        scale: root.app === "" ? 1 : appLayer.scale
        transform: Translate {
            x: root.app === "" ? 0 : root.appDx
            y: root.app === "" ? 0 : root.appDy
        }
        Keyboard {
            id: keyboard
            width: parent.width
            height: implicitHeight
            y: parent.height - height * root.keyboardShown
            visible: root.keyboardShown > 0
            onHideRequested: Qt.inputMethod.hide()
        }
    }

    // жест «домой»: снизу вверх
    Item {
        anchors.bottom: parent.bottom
        width: parent.width; height: 30
        visible: root.app !== ""
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom; anchors.bottomMargin: 9
            // шире (108 → 140) и не мигает: гаснет и проявляется вместе с переходом на главный экран и обратно,
            // в том числе за пальцем (просьба владельца, 2 декабря 2026). appAx.progress: 0 — главный, 1 — программа
            width: 140; height: 4; radius: 2
            color: Theme.muted
            opacity: 0.7 * appAx.progress
        }
        // палец ведёт переход (путь 260 dp от места, где жест его подхватил); смахнул вверх — домой.
        // Путь — от положения пальца при подхвате (centroid.scenePosition), не translation: в Qt 6.10 она в
        // момент подхвата 0, а со следующим движением сразу считается от точки касания — переход прыгал на
        // весь порог жеста (10 dp) за кадр. Так во всех жестах оболочки
        PointHandler { id: homeTouch }   // палец лёг в полосу — готовим слои размытия (homePrep)
        DragHandler {
            id: homeDrag
            target: null
            xAxis.enabled: false
            property bool on: false
            property real ty0: 0
            property real vy: 0       // последняя на ходу: к концу жеста Qt её обнуляет
            onActiveChanged: {
                if (active) {
                    on = root.appGestureBegin(false)
                    ty0 = centroid.scenePosition.y; vy = 0
                } else if (on) {
                    on = false
                    root.appGestureEnd(false, vy)
                }
            }
            onTranslationChanged: if (active && on) { vy = centroid.velocity.y; appAx.dragMove(centroid.scenePosition.y - ty0) }
        }
    }

    // жест «назад»: от левого края вправо (зона 30 dp, как в Попка Студио и Android 16). Что закрывает — по
    // порядку: клавиатуру, лист страницы, раздел программы (backKind() у страницы: "sheet", "page"), саму
    // программу. Раздел и программу палец ведёт (переход вбок); клавиатуру и лист — по отпусканию. Решение —
    // как у Axis: бросок вправо быстрее 650 dp/с или палец ушёл вправо хотя бы на 13 dp (5 % пути) — назад
    Item {
        y: Theme.statusBarHeight
        width: 30; height: parent.height - Theme.statusBarHeight - 30
        visible: root.app !== "" && !root.appOwnsBack
        // палец лёг в полосу — готовим слои размытия (homePrep, backCloses). Полоса лежит поверх содержимого
        // программы: палец пошёл по вертикали (листают ленту от левого края) — слои не нужны, убрать сразу
        PointHandler {
            id: backTouch
            readonly property bool flat: Math.abs(point.position.y - point.pressPosition.y) < 12
        }
        DragHandler {
            target: null
            yAxis.enabled: false
            property string kind: ""   // keyboard, sheet, page, app; "" — жест ничей
            property real tx0: 0
            property real dx: 0        // по ходу: к onActiveChanged(false) Qt сдвиг уже обнулил
            property real vx: 0
            onActiveChanged: {
                if (active) {
                    tx0 = centroid.scenePosition.x; dx = 0; vx = 0
                    const page = root.appPage
                    kind = root.keyboardUp ? "keyboard" : page && page.backKind ? page.backKind() : ""
                    if (kind === "page") page.backBegin()
                    else if (kind === "") kind = root.appGestureBegin(true) ? "app" : ""
                    return
                }
                const go = vx > 650 || (vx > -650 && dx >= 13)
                if (kind === "keyboard") { if (go) Qt.inputMethod.hide() }
                else if (kind === "sheet") { if (go) root.appPage.back() }
                else if (kind === "page") root.appPage.backEnd(vx)
                else if (kind === "app") root.appGestureEnd(true, -vx)
                kind = ""
            }
            onTranslationChanged: {
                if (!active) return
                dx = centroid.scenePosition.x - tx0; vx = centroid.velocity.x
                if (kind === "page") root.appPage.backMove(dx)
                else if (kind === "app") appAx.dragMove(-dx)
            }
        }
    }

    // строка состояния в полосе выреза камеры (StatusBar.qml); у программ и экранов, которые сами рисуют под
    // вырезом, её нет. Под AOD: он ниже по файлу и закрывает её
    StatusBar {
        width: parent.width
        now: root.now
        // на своём главном (не проекта студии) вместо времени — дата и место: время там крупно, в панели погоды
        home: root.projectHome === null ? Math.max(0, Math.min(1, root.homeOpacity)) * (root.app === "" || !appAx.atRest || appAx.progress < 1 ? 1 : 0) : 0
        visible: !root.app.startsWith("screen:") && !root.underCutout.includes(root.app) && !root.appFull
    }


    DevHud {
        visible: root.hudOn
        anchors.horizontalCenter: parent.horizontalCenter
        width: parent.width - 2 * Theme.margin
        y: Theme.statusBarHeight + 2
    }

    // Шторки быстрых настроек нет: убрана по решению владельца 2 декабря 2026 (прежний код — docs/archive/shade/).
    // Всё, что в ней было, есть в «Настройках».

    // кнопки громкости (ловит naomiPower до программ) → служба звука; громкость поверх всего. Экран погашен — без
    // плашки, громкость меняется, только если звук идёт (решает служба). На открытой «Камере» любая из двух кнопок —
    // затвор (docs/CAMERA.md): снимок по первому нажатию, удержание не снимает пачкой
    Connections {
        target: naomiPower
        function onVolumeKey(direction, repeat) {
            if (root.app === "camera" && cameraLoader.item && cameraLoader.item.open) {
                if (!repeat)
                    cameraLoader.item.shoot()
                return
            }
            naomiPhone.audio.call(direction > 0 ? "VolumeUp" : "VolumeDown")
            volumeOsd.show()
        }
        function onVolumeKeyDark(direction) {
            naomiPhone.audio.call("VolumeKeyDark", [direction])
        }
    }
    VolumeOsd {
        id: volumeOsd
        anchors.horizontalCenter: parent.horizontalCenter
        y: Theme.statusBarHeight + 46
    }

    AodScreen {
        id: aod
        anchors.fill: parent
        visible: root.aodAmount > 0
        amount: root.aodAmount
        screen: root.projectAod
        // на экране главный, ничего поверх: AOD — на месте; иначе — через чёрный, под ним — на главный
        homeUnder: root.app === "" && appAx.atRest
        deep: naomiPower.deep
        now: root.now
        onCovered: root.goHome()
    }

    // Гашение и включение экрана без AOD (naomiPower.blackout): «Затухание» в чёрный и «Проявление» из него
    Rectangle {
        anchors.fill: parent
        color: "#000000"
        opacity: naomiPower.blackout
        visible: opacity > 0
    }

    // замер плавности «строго» (tools/phone bench, frame_meter.h): невидимая точка вертится — кадр каждый период панели
    Rectangle {
        visible: naomiDisplay.spin
        width: 1; height: 1; opacity: 0.02
        RotationAnimation on rotation { running: naomiDisplay.spin; loops: Animation.Infinite; from: 0; to: 360; duration: 1000 }
    }
}
