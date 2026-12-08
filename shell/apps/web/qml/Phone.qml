// «Браузер» на телефоне (docs/WEB.md, «На телефоне»): отдельный процесс, окно — программа оболочки телефона
// (ShellView: external "web"). Одна страница во всё окно, снизу — полоса: «назад», «вперёд», адрес, «обновить».
// Сайты видят телефон: строка браузера — как у Chrome на Android (mobileAgent), страницы — мобильные.
// Касание адреса — правка: весь адрес выделен, клавиатура (KeyboardPanel) выезжает в окне браузера; «Ввод» —
// туда: адрес (с точкой и без пробелов) или поиск (searchUrl).
// Жест «назад» от левого края: есть куда — листает историю страницы сам браузер (заголовок окна начинается с «‹»,
// оболочка тогда край не берёт: ShellView, appOwnsBack); некуда — жест оболочки, браузер закрывается.
// Последний адрес помнится (~/.config/naomi/browser.ini) — открывается при следующем запуске.
import QtQuick
import QtQuick.Window
import QtCore
import QtWebEngine
import Qt.labs.folderlistmodel
import Naomi.Ui

Window {
    id: win
    width: 393
    height: 800
    visible: true
    color: Theme.canvas
    title: (view.canGoBack && !editing ? "‹ " : "") + (view.title || Lang.t("Браузер", "Browser"))

    readonly property string homeUrl: "https://duckduckgo.com/"
    readonly property string searchUrl: "https://duckduckgo.com/?q="
    property bool editing: false       // правится адрес
    property bool full: false          // видео на весь экран — полосы нет
    // Видео на весь экран и поворот (docs/WEB.md): окно — на весь экран (оболочка убирает строку состояния), датчик
    // положения включён, пока видео на весь экран и браузер перед глазами. Боком — страница повёрнута внутри окна
    // (turn, градусы по часовой) и получает размер «лёжа»: сайт видит широкий экран. Вверх ногами, лёжа на столе,
    // «не знаю» — как было; вышли из видео — снова стоя
    readonly property bool turnWanted: full && active
    property int turn: 0
    onFullChanged: { webHost.setFullscreen(full); if (!full) turn = 0 }
    onTurnWantedChanged: { webHost.watchOrientation(turnWanted); pose() }
    function pose() {
        const o = webHost.orientation
        if (!turnWanted) return
        if (o === "top-up") turn = 0
        else if (o === "left-up") turn = -90    // вверху левый край — верх картинки к нему
        else if (o === "right-up") turn = 90
    }
    Connections {
        target: webHost
        function onOrientationChanged() { win.pose() }
    }
    property var download: null        // последняя загрузка — для сообщения над полосой (dlNote)

    Settings {
        id: conf
        location: StandardPaths.writableLocation(StandardPaths.GenericConfigLocation) + "/naomi/browser.ini"
        category: "browser"
        property string lastUrl: ""
    }

    // зона жеста «домой» оболочки (ShellView: 30 точек снизу) — над ней полоса не стоит, касание туда не дошло бы
    readonly property real gestureZone: 30
    readonly property real barHeight: 56
    readonly property real kbHeight: kbd.visibleHeight
    // полоса: над клавиатурой, когда правится адрес; при клавиатуре для поля сайта — прячется (место — странице)
    readonly property bool barShown: !full && (editing || kbHeight < 1)

    WebEngineProfilePrototype {
        id: proto
        storageName: "naomi-web-phone"
        persistentStoragePath: webDataDir
        cachePath: webCacheDir
        persistentCookiesPolicy: WebEngineProfile.ForcePersistentCookies
    }

    Flickable {
        id: tallFlick
        visible: webTall > 0
        anchors.fill: parent
        z: 1
        contentHeight: view.height
        boundsBehavior: Flickable.StopAtBounds
    }

    WebEngineView {
        id: view
        // боком (win.turn) — повёрнута вокруг середины окна, ширина и высота окна меняются местами
        readonly property bool turned: win.turn !== 0
        x: turned ? (parent.width - parent.height) / 2 : 0
        width: turned ? parent.height : parent.width
        rotation: win.turn
        // Проба «контейнер» (docs/SMOOTH.md, раздел 11; NAOMI_WEB_TALL=N): страница нарисована высотой в N экранов,
        // и двигает её не движок, а наш слой (tallFlick ниже) — по целым пикселям экрана
        y: turned ? (parent.height - parent.width) / 2
           : webTall > 0 ? -Math.round(tallFlick.contentY * Screen.devicePixelRatio) / Screen.devicePixelRatio : 0
        // снизу: правка адреса — клавиатура и полоса над ней; поле сайта — только клавиатура; иначе — полоса и зона жеста
        height: turned ? parent.width
                : (parent.height - (win.full ? 0 : win.editing ? win.kbHeight + win.barHeight
                                    : win.kbHeight >= 1 ? win.kbHeight : win.barHeight + win.gestureZone))
                  * (webTall > 0 ? webTall : 1)
        backgroundColor: "#ffffff"
        enabled: !picker.visible && !sheet.visible   // под экраном выбора файла и листом вопроса страница касаний не получает
        settings.localContentCanAccessFileUrls: false   // скачанный файл, открытый из «Загрузок», другие файлы не читает
        settings.pluginsEnabled: true                 // PDF открывается в странице встроенным просмотром движка
        settings.javascriptCanAccessClipboard: true   // кнопки «скопировать» на сайтах (document.execCommand)
        // вопрос сайта: alert, confirm, prompt, «уйти со страницы?» — своим листом (PhoneSheet), а не окном движка
        onJavaScriptDialogRequested: (request) => {
            request.accepted = true
            const leave = request.type === JavaScriptDialogRequest.DialogTypeBeforeUnload
            sheet.ask({
                site: win.host(String(request.securityOrigin)),
                message: leave ? Lang.t("Уйти со страницы? Введённое может не сохраниться.",
                                        "Leave this page? Changes you made may not be saved.")
                               : request.message,
                ok: leave ? Lang.t("Уйти", "Leave") : Lang.t("ОК", "OK"),
                cancel: request.type === JavaScriptDialogRequest.DialogTypeAlert ? ""
                        : leave ? Lang.t("Остаться", "Stay") : Lang.t("Отмена", "Cancel"),
                input: request.type === JavaScriptDialogRequest.DialogTypePrompt,
                text: request.defaultText,
                done: (ok, text) => { if (ok) request.dialogAccept(text); else request.dialogReject() }
            })
        }
        // Сайт просит буфер обмена (navigator.clipboard) — спросить владельца; ответ движок помнит для сайта.
        // Остальные просьбы (место, камера, уведомления) не трогаем: этого на телефоне пока нет
        onPermissionRequested: (permission) => {
            if (permission.permissionType !== WebEnginePermission.PermissionType.ClipboardReadWrite)
                return
            sheet.ask({
                site: win.host(String(permission.origin)),
                message: Lang.t("Сайт просит доступ к буферу обмена: сможет класть туда текст и читать то, что вы скопировали.",
                                "This site asks for the clipboard: it will be able to put text there and read what you copied."),
                ok: Lang.t("Разрешить", "Allow"),
                cancel: Lang.t("Запретить", "Deny"),
                input: false, text: "",
                done: (ok) => { if (ok) permission.grant(); else permission.deny() }
            })
        }
        settings.fullScreenSupportEnabled: true
        settings.dnsPrefetchEnabled: true
        settings.touchIconsEnabled: true
        settings.showScrollBars: false
        onFullScreenRequested: (request) => {
            request.accept()
            win.full = request.toggleOn
        }
        // окно просят (target=_blank, window.open) — вкладок пока нет: открыть здесь же
        onNewWindowRequested: (request) => view.acceptAsNewWindow(request)
        // сайт просит файл («прикрепить фото») — свой экран выбора (picker ниже), а не окно движка «как на компьютере»
        onFileDialogRequested: (request) => {
            request.accepted = true
            if (request.mode === FileDialogRequest.FileModeSave || request.mode === FileDialogRequest.FileModeUploadFolder)
                request.dialogReject()   // «сохранить как» и «папка целиком» — пока нет
            else
                picker.show(request)
        }
        // идёт видео (videoScript) — оболочке «экран не гасить»; только пока браузер открыт перед глазами
        onJavaScriptConsoleMessage: (level, message, line, source) => {
            if (message === webHost.token && win.active)
                webHost.keepScreenOn()
        }
        onUrlChanged: {
            const u = String(url)
            if (u.startsWith("http"))
                conf.lastUrl = u
        }
        onRenderProcessTerminated: (status, code) => {
            if (status !== WebEngineView.NormalTerminationStatus)
                reloadLater.start()
        }
    }
    Timer { id: reloadLater; interval: 500; onTriggered: view.reload() }

    // жест «назад» от левого края — по истории страницы (только когда есть куда: иначе край берёт оболочка).
    // Зона касания, а не DragHandler: касание у края сразу забирает страница (Chromium держит его за собой), и
    // DragHandler поверх неё ничего не получал (2 декабря 2026). Решение — как у оболочки: бросок вправо быстрее
    // 650 точек/с или палец ушёл на 60 точек
    MultiPointTouchArea {
        id: edge
        x: 0
        width: 24
        anchors.top: parent.top
        anchors.bottom: view.bottom
        visible: view.canGoBack && !win.editing && !win.full
        maximumTouchPoints: 1
        mouseEnabled: false
        property real dx: 0
        property real y0: 0
        property real x0: 0
        property real vx: 0
        property real lastX: 0
        property double lastT: 0
        touchPoints: TouchPoint { id: edgePoint }
        onPressed: (points) => {
            x0 = lastX = points[0].sceneX; y0 = points[0].sceneY; lastT = Date.now(); dx = 0; vx = 0
        }
        onUpdated: (points) => {
            const p = points[0], now = Date.now()
            if (now > lastT) vx = (p.sceneX - lastX) * 1000 / (now - lastT)
            lastX = p.sceneX; lastT = now; y0 = p.sceneY
            dx = Math.max(0, p.sceneX - x0)
        }
        onReleased: {
            if (vx > 650 || (vx > -650 && dx >= 60))
                view.goBack()
            dx = 0
        }
        onCanceled: dx = 0
    }
    // кружок со стрелкой выезжает за пальцем; дошёл до порога — янтарный
    Rectangle {
        width: 40; height: 40; radius: 20
        y: Math.max(0, Math.min(view.height - height, edge.y0 - height / 2))
        x: -width + Math.min(edge.dx, 90) * 0.8
        visible: edge.dx > 0
        color: edge.dx >= 60 ? Theme.amber : Theme.surfaceHigh
        Text {
            anchors.centerIn: parent
            text: "arrow_back"
            font.family: "Material Symbols Rounded"; font.pixelSize: 22
            color: edge.dx >= 60 ? Theme.canvas : Theme.text
        }
    }

    // ход загрузки — тонкая полоса над нижней полосой
    Rectangle {
        anchors.left: parent.left
        anchors.bottom: view.bottom
        height: 2
        width: parent.width * view.loadProgress / 100
        color: Theme.amber
        visible: view.loading && !win.full
    }

    // нижняя полоса
    Rectangle {
        id: bar
        anchors.left: parent.left
        anchors.right: parent.right
        y: view.y + view.height
        height: win.barHeight
        color: Theme.canvas
        visible: win.barShown

        Row {
            id: leftButtons
            anchors.left: parent.left; anchors.leftMargin: 6
            anchors.verticalCenter: parent.verticalCenter
            visible: !win.editing
            BarButton { icon: "arrow_back_ios_new"; enabled: view.canGoBack; onTapped: view.goBack() }
            BarButton { icon: "arrow_forward_ios"; enabled: view.canGoForward; onTapped: view.goForward() }
        }

        // адрес: в покое — сайт (без www), правка — весь адрес
        Rectangle {
            id: pill
            anchors.left: win.editing ? parent.left : leftButtons.right
            anchors.right: win.editing ? cancel.left : rightButton.left
            anchors.leftMargin: win.editing ? 12 : 4
            anchors.rightMargin: 4
            anchors.verticalCenter: parent.verticalCenter
            height: 42
            radius: 21
            color: Theme.surface

            Text {
                id: lock
                anchors.left: parent.left; anchors.leftMargin: 14
                anchors.verticalCenter: parent.verticalCenter
                visible: !win.editing && String(view.url).startsWith("https:")
                text: "lock"
                font.family: "Material Symbols Rounded"; font.pixelSize: 15
                font.variableAxes: ({ "FILL": 1 })
                color: Theme.dim
            }
            Text {
                anchors.left: lock.visible ? lock.right : parent.left
                anchors.leftMargin: lock.visible ? 6 : 16
                anchors.right: parent.right; anchors.rightMargin: 16
                anchors.verticalCenter: parent.verticalCenter
                visible: !win.editing
                text: win.host(String(view.url)) || Lang.t("Адрес или поиск", "Search or type address")
                elide: Text.ElideRight
                horizontalAlignment: lock.visible ? Text.AlignLeft : Text.AlignHCenter
                font.family: Theme.sans; font.pixelSize: 16
                color: win.host(String(view.url)) ? Theme.text : Theme.dim
            }
            TapHandler { enabled: !win.editing; onTapped: win.startEdit() }

            TextInput {
                id: field
                anchors.left: parent.left; anchors.leftMargin: 16
                anchors.right: parent.right; anchors.rightMargin: 16
                anchors.verticalCenter: parent.verticalCenter
                visible: win.editing
                clip: true
                font.family: Theme.sans; font.pixelSize: 16
                color: Theme.text
                selectionColor: Theme.amberEdge
                selectedTextColor: Theme.text
                selectByMouse: true
                inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhLatinOnly | Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
                onAccepted: win.go(text)
                onActiveFocusChanged: if (!activeFocus && win.editing) win.stopEdit()
                Text {
                    anchors.fill: parent
                    visible: field.text === ""
                    text: Lang.t("Адрес или поиск", "Search or type address")
                    font: field.font
                    color: Theme.dim
                    verticalAlignment: Text.AlignVCenter
                }
            }
        }

        Text {
            id: cancel
            anchors.right: parent.right; anchors.rightMargin: 14
            anchors.verticalCenter: parent.verticalCenter
            visible: win.editing
            text: Lang.t("Отмена", "Cancel")
            font.family: Theme.sans; font.pixelSize: 16
            color: Theme.amber
            TapHandler { onTapped: win.stopEdit() }
        }

        Row {
            id: rightButton
            anchors.right: parent.right; anchors.rightMargin: 6
            anchors.verticalCenter: parent.verticalCenter
            visible: !win.editing
            // «Загрузки» — кнопка есть, только когда в папке загрузок что-то лежит
            BarButton { icon: "download"; visible: dlFiles.count > 0; onTapped: picker.showDownloads() }
            BarButton {
                icon: view.loading ? "close" : "refresh"
                onTapped: view.loading ? view.stop() : view.reload()
            }
        }
        FolderListModel { id: dlFiles; folder: picker.downloads; showDotAndDotDot: false; showHidden: false }
    }

    // Выбор файла для сайта: папки телефона списком, у картинок — миниатюра. Касание файла — отдать сайту.
    Rectangle {
        id: picker
        anchors.fill: parent
        visible: false
        color: Theme.canvas
        property var request: null
        property bool browse: false   // не выбор файла для сайта, а «Загрузки»: касание — открыть, долгое — удалить
        readonly property url home: StandardPaths.writableLocation(StandardPaths.HomeLocation)
        readonly property url pictures: StandardPaths.writableLocation(StandardPaths.PicturesLocation)
        readonly property url downloads: StandardPaths.writableLocation(StandardPaths.DownloadLocation)
        function show(r) { request = r; browse = false; files.folder = pictures; visible = true }
        function showDownloads() { request = null; browse = true; files.folder = downloads; visible = true }
        // что браузер покажет сам: картинки, PDF, видео, звук, текст
        function viewable(name) { return /\.(jpe?g|png|webp|gif|bmp|avif|pdf|txt|mp4|webm|mkv|mov|mp3|m4a|ogg|opus|flac|wav)$/i.test(name) }
        function openFile(name, fileUrl) {
            if (!viewable(name)) {
                sheet.ask({ site: name, message: Lang.t("Этот файл на телефоне пока открыть нечем.",
                                                        "Nothing on the phone can open this file yet."),
                            ok: Lang.t("ОК", "OK"), cancel: "", input: false, text: "", done: () => {} })
                return
            }
            finish("")
            view.url = fileUrl
        }
        function removeFile(name, path) {
            sheet.ask({ site: name, message: Lang.t("Удалить этот файл из «Загрузок»?", "Delete this file from Downloads?"),
                        ok: Lang.t("Удалить", "Delete"), cancel: Lang.t("Отмена", "Cancel"), input: false, text: "",
                        done: (ok) => { if (ok) webHost.removeDownload(path) } })
        }
        function finish(path) {
            const r = request
            request = null
            visible = false
            if (r) {
                if (path) r.dialogAccept([path])
                else r.dialogReject()
            }
            view.forceActiveFocus()
        }
        function same(a, b) { return String(a).replace(/\/$/, "") === String(b).replace(/\/$/, "") }
        function folderName(u) {
            if (same(u, home)) return Lang.t("Память телефона", "Phone storage")
            if (same(u, pictures)) return Lang.t("Фото", "Photos")
            if (same(u, downloads)) return Lang.t("Загрузки", "Downloads")
            return decodeURIComponent(String(u).replace(/\/$/, "").split("/").pop())
        }
        FolderListModel {
            id: files
            showDirsFirst: true
            showHidden: false
            showDotAndDotDot: false
            sortField: FolderListModel.Time
        }

        Item {
            id: pickerHead
            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
            height: 56
            Text {
                anchors.left: parent.left; anchors.leftMargin: 18
                anchors.right: pickerCancel.left; anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                text: picker.browse ? Lang.t("Загрузки", "Downloads") : Lang.t("Выберите файл", "Choose a file")
                elide: Text.ElideRight
                font.family: Theme.sans; font.pixelSize: 20
                color: Theme.text
            }
            Text {
                id: pickerCancel
                anchors.right: parent.right; anchors.rightMargin: 18
                anchors.verticalCenter: parent.verticalCenter
                text: picker.browse ? Lang.t("Закрыть", "Close") : Lang.t("Отмена", "Cancel")
                font.family: Theme.sans; font.pixelSize: 16
                color: Theme.amber
                TapHandler { margin: 14; onTapped: picker.finish("") }
            }
        }
        Row {
            id: pickerPlaces
            anchors.left: parent.left; anchors.leftMargin: 14
            anchors.top: pickerHead.bottom
            spacing: 8
            visible: !picker.browse
            Repeater {
                model: [
                    { name: Lang.t("Фото", "Photos"), where: picker.pictures },
                    { name: Lang.t("Загрузки", "Downloads"), where: picker.downloads },
                    { name: Lang.t("Память", "Storage"), where: picker.home }
                ]
                Rectangle {
                    required property var modelData
                    readonly property bool here: picker.same(files.folder, modelData.where)
                    width: placeName.implicitWidth + 28; height: 36; radius: 18
                    color: here ? Theme.amber : Theme.surface
                    Text {
                        id: placeName
                        anchors.centerIn: parent
                        text: parent.modelData.name
                        font.family: Theme.sans; font.pixelSize: 15
                        color: parent.here ? Theme.canvas : Theme.text
                    }
                    TapHandler { onTapped: files.folder = parent.modelData.where }
                }
            }
        }
        // где мы; касание — на папку выше (выше памяти телефона не пускаем)
        Item {
            id: pickerPath
            anchors.left: parent.left; anchors.right: parent.right
            anchors.top: picker.browse ? pickerHead.bottom : pickerPlaces.bottom
            anchors.topMargin: picker.browse ? 0 : 8
            height: 44
            readonly property url rootDir: picker.browse ? picker.downloads : picker.home
            readonly property bool canUp: !picker.same(files.folder, rootDir) && String(files.folder).startsWith(String(rootDir))
            Text {
                id: upIcon
                anchors.left: parent.left; anchors.leftMargin: 18
                anchors.verticalCenter: parent.verticalCenter
                visible: pickerPath.canUp
                text: "arrow_upward"
                font.family: "Material Symbols Rounded"; font.pixelSize: 20
                color: Theme.dim
            }
            Text {
                anchors.left: upIcon.visible ? upIcon.right : parent.left
                anchors.leftMargin: upIcon.visible ? 10 : 18
                anchors.right: parent.right; anchors.rightMargin: 18
                anchors.verticalCenter: parent.verticalCenter
                text: picker.browse && !pickerPath.canUp
                      ? Lang.t("Касание — открыть, долгое нажатие — удалить", "Tap to open, press and hold to delete")
                      : picker.folderName(files.folder)
                elide: Text.ElideMiddle
                font.family: Theme.sans; font.pixelSize: 15
                color: Theme.dim
            }
            TapHandler { enabled: pickerPath.canUp; onTapped: files.folder = files.parentFolder }
        }
        ListView {
            id: fileList
            anchors.left: parent.left; anchors.right: parent.right
            anchors.top: pickerPath.bottom; anchors.bottom: parent.bottom
            anchors.bottomMargin: win.gestureZone
            clip: true
            model: files
            delegate: Item {
                id: row
                required property string fileName
                required property string filePath
                required property url fileUrl
                required property bool fileIsDir
                readonly property bool picture: !fileIsDir && /\.(jpe?g|png|webp|gif|bmp)$/i.test(fileName)
                width: fileList.width
                height: 64
                Rectangle {
                    id: thumb
                    anchors.left: parent.left; anchors.leftMargin: 18
                    anchors.verticalCenter: parent.verticalCenter
                    width: 48; height: 48; radius: 10
                    color: Theme.surface
                    clip: true
                    Text {
                        anchors.centerIn: parent
                        visible: !row.picture || preview.status !== Image.Ready
                        text: row.fileIsDir ? "folder" : row.picture ? "image" : "draft"
                        font.family: "Material Symbols Rounded"; font.pixelSize: 24
                        color: row.fileIsDir ? Theme.amber : Theme.dim
                    }
                    Image {
                        id: preview
                        anchors.fill: parent
                        source: row.picture ? row.fileUrl : ""
                        sourceSize.width: 144; sourceSize.height: 144
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                        cache: false
                    }
                }
                Text {
                    anchors.left: thumb.right; anchors.leftMargin: 14
                    anchors.right: parent.right; anchors.rightMargin: 18
                    anchors.verticalCenter: parent.verticalCenter
                    text: row.fileName
                    elide: Text.ElideMiddle
                    font.family: Theme.sans; font.pixelSize: 16
                    color: Theme.text
                }
                TapHandler {
                    onTapped: {
                        if (row.fileIsDir) files.folder = row.fileUrl
                        else if (picker.browse) picker.openFile(row.fileName, row.fileUrl)
                        else picker.finish(row.filePath)
                    }
                    onLongPressed: if (picker.browse && !row.fileIsDir) picker.removeFile(row.fileName, row.filePath)
                }
            }
            Text {
                anchors.centerIn: parent
                visible: fileList.count === 0 && files.status === FolderListModel.Ready
                text: Lang.t("Здесь пусто", "Nothing here")
                font.family: Theme.sans; font.pixelSize: 16
                color: Theme.dim
            }
        }
    }

    // сообщение о загрузке над полосой: идёт (с отменой) → готово или не вышло, через 5 с прячется
    Rectangle {
        id: dlNote
        readonly property var d: win.download
        readonly property bool going: d !== null && d.state === WebEngineDownloadRequest.DownloadInProgress
        anchors.left: parent.left; anchors.right: parent.right
        anchors.bottom: bar.top
        anchors.margins: 10
        height: 48
        radius: 14
        color: Theme.surfaceHigh
        visible: d !== null && !win.full && !picker.visible
        Text {
            anchors.left: parent.left; anchors.leftMargin: 16
            anchors.right: dlCancel.visible ? dlCancel.left : parent.right; anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            elide: Text.ElideMiddle
            font.family: Theme.sans; font.pixelSize: 15
            color: Theme.text
            text: {
                const d = dlNote.d
                if (d === null) return ""
                const name = d.downloadFileName
                if (d.state === WebEngineDownloadRequest.DownloadCompleted)
                    return Lang.t("Скачано в «Загрузки»: ", "Saved to Downloads: ") + name
                if (d.state === WebEngineDownloadRequest.DownloadInterrupted)
                    return Lang.t("Не скачалось: ", "Download failed: ") + name
                if (d.state === WebEngineDownloadRequest.DownloadCancelled)
                    return Lang.t("Загрузка отменена: ", "Download cancelled: ") + name
                const part = d.totalBytes > 0 ? " · " + Math.floor(d.receivedBytes * 100 / d.totalBytes) + " %" : ""
                return Lang.t("Скачивается", "Downloading") + part + ": " + name
            }
        }
        Text {
            id: dlCancel
            anchors.right: parent.right; anchors.rightMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            visible: dlNote.going
            text: Lang.t("Отмена", "Cancel")
            font.family: Theme.sans; font.pixelSize: 15
            color: Theme.amber
            TapHandler { margin: 12; onTapped: dlNote.d.cancel() }
        }
        // «Скачано» — касание открывает «Загрузки»
        TapHandler {
            enabled: dlNote.d !== null && dlNote.d.state === WebEngineDownloadRequest.DownloadCompleted
            onTapped: { win.download = null; picker.showDownloads() }
        }
        Timer {
            interval: 5000
            running: dlNote.d !== null && !dlNote.going && dlNote.d.state !== WebEngineDownloadRequest.DownloadRequested
            onTriggered: win.download = null
        }
    }

    PhoneSheet {
        id: sheet
        bottomGap: win.kbHeight >= 1 ? win.kbHeight : win.gestureZone
    }

    KeyboardPanel {
        id: kbd
        onDismissed: { if (win.editing) win.stopEdit(); else view.forceActiveFocus() }
    }

    component BarButton: Item {
        id: btn
        property string icon
        signal tapped()
        width: 46; height: 46
        opacity: enabled ? 1 : 0.3
        Text {
            anchors.centerIn: parent
            text: btn.icon
            font.family: "Material Symbols Rounded"; font.pixelSize: 22
            color: Theme.text
        }
        TapHandler { onTapped: btn.tapped() }
    }

    // сайт для строки: без схемы, без www и без пути
    function host(u) {
        if (!u.startsWith("http"))
            return ""
        return u.replace(/^https?:\/\//, "").replace(/^www\./, "").split(/[\/?#]/)[0]
    }
    // Сценарий на каждой странице и во вложенных рамках (плееры): пока на виду играет видео — раз в 10 с метка в
    // журнал страницы (main.cpp, PhoneHost). Немые зацикленные ролики-«гифки» и крошечные не в счёт.
    function videoScript(token) {
        return "(function(){function on(){if(document.visibilityState!=='visible')return false;"
             + "for(const v of document.querySelectorAll('video')){"
             + "if(v.paused||v.ended||v.readyState<3||!v.videoWidth||(v.loop&&v.muted))continue;"
             + "const r=v.getBoundingClientRect();"
             + "if(r.width>=120&&r.height>=80&&r.bottom>0&&r.top<innerHeight)return true}return false}"
             + "setInterval(function(){if(on())console.debug('" + token + "')},10000)})()"
    }
    function startEdit() {
        editing = true
        field.text = String(view.url).startsWith("http") ? String(view.url) : ""
        field.forceActiveFocus()
        field.selectAll()
        Qt.inputMethod.show()
    }
    function stopEdit() {
        editing = false
        Qt.inputMethod.hide()
        view.forceActiveFocus()
    }
    // адрес (есть схема, или «что-то.что-то» без пробелов) — туда; иначе — поиск
    function go(text) {
        const t = text.trim()
        if (t === "")
            return
        if (/^[a-z][a-z0-9+.-]*:/i.test(t) && !/^[^\/]+:\d/.test(t) || t.startsWith("about:"))
            view.url = t
        else if (!/\s/.test(t) && /^[^\/]+\.[a-z]{2,}(:\d+)?(\/.*)?$/i.test(t) || /^localhost(:\d+)?(\/.*)?$/.test(t)
                 || /^[^\/\s]+:\d+(\/.*)?$/.test(t))
            view.url = "https://" + t
        else
            view.url = searchUrl + encodeURIComponent(t)
        stopEdit()
    }

    Component.onCompleted: {
        // профиль — когда все его свойства заданы (иначе движок молча берёт «инкогнито», docs/WEB.md)
        const profile = proto.instance()
        profile.downloadPath = webDownloadDir
        // как Chrome на Android: та же версия движка, «Mobile» — сайты отдают мобильные страницы
        const chrome = (profile.httpUserAgent.match(/Chrome\/([0-9]+)/) || [, "140"])[1]
        profile.httpUserAgent = "Mozilla/5.0 (Linux; Android 10; K) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/"
                                + chrome + ".0.0.0 Mobile Safari/537.36"
        // «Я телефон» до конца: подсказки о браузере (navigator.userAgentData, заголовки Sec-CH-UA-*) — как у Chrome
        // на Android, под стать строке выше; раньше они говорили «Linux, не мобильный», и часть сайтов верила им
        profile.clientHints.platform = "Android"
        profile.clientHints.platformVersion = "10.0.0"
        profile.clientHints.mobile = true
        profile.clientHints.model = "K"
        profile.clientHints.arch = ""
        profile.clientHints.bitness = ""
        profile.clientHints.formFactors = ["Mobile"]
        // navigator.platform — как на Android (движок отвечал «Linux x86_64»); в мире страницы, до её сценариев
        const platform = WebEngine.script()
        platform.name = "naomi-platform"
        platform.sourceCode = "try{Object.defineProperty(Navigator.prototype,'platform',{get:function(){return 'Linux armv81'},configurable:true})}catch(e){}"
        platform.injectionPoint = WebEngineScript.DocumentCreation
        platform.worldId = WebEngineScript.MainWorld
        platform.runsOnSubFrames = true
        profile.userScripts.insert(platform)
        // язык сайтам — как у оболочки (движку — main.cpp, --lang)
        profile.httpAcceptLanguage = Lang.code === "ru" ? "ru-RU,ru;q=0.9,en-US;q=0.8,en;q=0.7" : "en-US,en;q=0.9"
        const video = WebEngine.script()
        video.name = "naomi-video-awake"
        video.sourceCode = videoScript(webHost.token)
        video.injectionPoint = WebEngineScript.DocumentReady
        video.worldId = WebEngineScript.ApplicationWorld
        video.runsOnSubFrames = true
        profile.userScripts.insert(video)
        // выпадающие списки сайтов — своим листом (scripts/select.js)
        const select = WebEngine.script()
        select.name = "naomi-select"
        select.sourceUrl = webScripts + "/select.js"
        select.injectionPoint = WebEngineScript.DocumentCreation
        select.worldId = WebEngineScript.ApplicationWorld
        select.runsOnSubFrames = true
        profile.userScripts.insert(select)
        // Видео раскодирует видеоблок (webHost.hwVideo): YouTube без AV1 — его видеоблок не умеет, и он ушёл бы на
        // процессор; YouTube берёт VP9 (scripts/youtube-noav1.js). Видеоблок выключен — как было, без сценария
        if (webHost.hwVideo) {
            const codecs = WebEngine.script()
            codecs.name = "naomi-youtube-codecs"
            codecs.sourceUrl = webScripts + "/youtube-noav1.js"
            codecs.injectionPoint = WebEngineScript.DocumentCreation
            codecs.worldId = WebEngineScript.MainWorld
            codecs.runsOnSubFrames = true
            profile.userScripts.insert(codecs)
            // и ролики в 1080p по умолчанию (scripts/youtube-hd.js): YouTube по размеру окна ставил телефону 480p
            const hd = WebEngine.script()
            hd.name = "naomi-youtube-hd"
            hd.sourceUrl = webScripts + "/youtube-hd.js"
            hd.injectionPoint = WebEngineScript.DocumentCreation
            hd.worldId = WebEngineScript.MainWorld
            hd.runsOnSubFrames = true
            profile.userScripts.insert(hd)
        }
        profile.downloadRequested.connect((download) => { download.accept(); win.download = download })
        webFilter.attach(profile)
        view.profile = profile
        view.url = conf.lastUrl !== "" ? conf.lastUrl : homeUrl
    }
}
