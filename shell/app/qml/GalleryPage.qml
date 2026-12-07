// «Галерея» (docs/GALLERY.md; просьба владельца 2 декабря 2026). Два экрана: сетка плиток и просмотр на весь экран.
//
// Сетка: сверху слева название «Медиатека» и число объектов (как шапка «Настроек»), под ними плитки — новые сверху.
// Двумя пальцами меняется число плиток в ряду, от 3 до 6 (сначала 3): развели пальцы — плитки крупнее, свели — мельче.
// Переход плавный и идёт за пальцами: есть два листа плиток — нынешний (front) и следующий, с другим числом в ряду.
// Плитка под пальцами (якорь) есть на обоих; оба листа растягиваются вокруг неё так, что размер плитки у них всё
// время одинаковый, а сама она едет со своего места на нынешнем листе к месту на следующем. Нынешний лист при этом
// тает, следующий лежит под ним. Дошли до конца — листы меняются ролями, и жест идёт дальше, к следующему числу.
// Отпустили посреди пути — доезжает само: прошли треть — вперёд, иначе обратно.
//
// Листы — не GridView: прокрутку ведёт общий Scroll (инерция как на всех экранах), а лист рисует только плитки
// рядом с экраном. Плиток-элементов постоянное число (slots), каждая показывает объект с номером, равным её номеру
// по модулю slots: при прокрутке на ряд меняется содержимое только одного ряда элементов.
//
// Просмотр: касание плитки открывает объект на весь экран (переход вбок, как раздел «Настроек»); пальцем влево и
// вправо — соседние; сверху по центру — дата и время съёмки; жест «назад» от левого края возвращает в сетку
// (backKind / backBegin / backMove / backEnd — как у SettingsPage). Видео (VideoView, video_player.h): открывается
// первым кадром и стоит; касание кадра или кнопки внизу — пуск и пауза; внизу — полоса времени, по ней можно
// вести пальцем. Ушли на соседний объект или закрыли просмотр — видео встаёт на паузу. Звука нет.
// Справа внизу — корзина: файл удаляется сразу и навсегда, без подтверждения.
import QtQuick
import Naomi.Ui
import Naomi.Shell

Item {
    id: page
    property bool open: false           // галерея открыта в оболочке

    readonly property int minCols: 3
    readonly property int maxCols: 6
    readonly property real topPad: Theme.statusBarHeight + Theme.headTop + 84   // место шапки над первым рядом
    readonly property real bottomPad: 40
    readonly property int count: naomiGallery.count
    readonly property int rev: naomiGallery.revision                // список сменился — плитки перечитать

    onOpenChanged: if (open) naomiGallery.rescan()
    Component.onCompleted: naomiGallery.rescan()
    // открыли с главного экрана — всегда с сетки (как «Настройки» — с главной страницы)
    function reset() {
        viewAx.jump(0)
        viewing = false
    }

    // ── сетка: два листа ──
    property int front: 0               // какой лист сейчас главный: 0 или 1
    property int cols0: 3               // плиток в ряду у листа 0 и у листа 1
    property int cols1: 4
    readonly property int cols: front === 0 ? cols0 : cols1
    property int target: 0              // к какому числу в ряду идёт переход; 0 — перехода нет
    property real t: 0                  // ход перехода: 0 — нынешний лист, 1 — следующий
    property real yBack: 0              // прокрутка следующего листа
    property point pf                   // середина плитки-якоря на экране: на нынешнем листе
    property point pb                   //   и на следующем
    property real pinchBase: 3
    readonly property real scrollY: sc.contentY

    function clamp(v, a, b) { return Math.max(a, Math.min(b, v)) }
    function fullHeight(c) { return topPad + Math.ceil(count / c) * (width / c) + bottomPad }
    function maxY(c) { return Math.max(0, fullHeight(c) - height) }
    // номер объекта в точке экрана; −1 — мимо
    function indexAt(px, py) {
        const c = width / cols, yy = py + sc.contentY - topPad
        if (yy < 0 || px < 0 || px >= width) return -1
        const i = Math.floor(yy / c) * cols + Math.floor(px / c)
        return i < count ? i : -1
    }

    // начать переход к m плиткам в ряду; (px, py) — точка между пальцами
    function begin(m, px, py) {
        const n = cols, cf = width / n, cb = width / m, yf = sc.contentY
        const a = clamp(Math.floor((py + yf - topPad) / cf) * n + clamp(Math.floor(px / cf), 0, n - 1), 0, count - 1)
        pf = Qt.point((a % n + 0.5) * cf, topPad + (Math.floor(a / n) + 0.5) * cf - yf)
        // следующий лист прокручен так, чтобы якорь остался на той же высоте (насколько пускают края списка)
        const rowB = Math.floor(a / m)
        const yb = clamp(topPad + (rowB + 0.5) * cb - pf.y, 0, maxY(m))
        pb = Qt.point((a % m + 0.5) * cb, topPad + (rowB + 0.5) * cb - yb)
        yBack = yb
        if (front === 0) cols1 = m
        else cols0 = m
        target = m
    }
    // переход дошёл: следующий лист становится главным. Сначала прокрутка, потом смена ролей — новый главный
    // при этом не вздрагивает (его прокрутка уже та же)
    function commit() {
        sc.contentY = yBack
        front = 1 - front
        target = 0
        t = 0
    }
    function cancel() { target = 0; t = 0 }

    function pinchBegin() {
        tAnim.stop()
        if (target > 0) { if (t >= 0.5) commit(); else cancel() }
        sc.halt()
        pinchBase = cols
    }
    // s — во сколько раз пальцы разошлись с начала жеста
    function pinchMove(s, px, py) {
        if (count === 0 || s <= 0) return
        const c = clamp(pinchBase / Math.pow(s, 1.4), minCols, maxCols)   // число в ряду «с дробью»
        for (let guard = 0; guard < 4; guard++) {
            const n = cols
            if (target > 0 && (target - n) * (c - n) <= 0) cancel()       // пальцы пошли в обратную сторону
            if (target === 0) {
                if (Math.abs(c - n) < 0.03) return
                begin(c > n ? n + 1 : n - 1, px, py)
            }
            const tt = Math.abs(c - n)
            if (tt < 1) { t = tt; return }
            commit()                                                      // прошли целый шаг — дальше к следующему
        }
    }
    function pinchEnd() {
        if (target === 0) return
        tAnim.to = t > 0.3 ? 1 : 0
        tAnim.duration = 240 * Math.max(0.35, Math.abs(tAnim.to - t))
        tAnim.start()
    }
    NumberAnimation {
        id: tAnim
        target: page; property: "t"
        easing.type: Easing.OutCubic
        onFinished: { if (page.t >= 1) page.commit(); else page.cancel() }
    }

    // ── просмотр ──
    property bool viewing: false
    property bool scrubbing: false      // палец на полосе времени видео — лента в это время не листается
    readonly property int current: pager.at
    Axis { id: viewAx; dir: -1; shift: 28; onSettled: (at) => { if (at === 0) page.viewing = false } }   // 0 — сетка, 1 — просмотр
    function openViewer(i) {
        if (i < 0 || i >= count) return
        viewing = true
        pager.positionViewAtIndex(i, ListView.Beginning)
        pager.at = i
        viewAx.goTo(1, 300, false)
    }
    function closeViewer() {
        // сетка — так, чтобы плитка, на которой остановились, была на экране
        const c = width / cols, top = topPad + Math.floor(current / cols) * c - sc.contentY
        if (top < topPad || top + c > height - bottomPad)
            sc.contentY = clamp(top + sc.contentY - (height - c) / 2, 0, maxY(cols))
        viewAx.goTo(0, 260, true)
    }
    // корзина в просмотре: файл стирается сразу и навсегда, без вопроса (просьба владельца 7 декабря 2026);
    // на экране — следующий объект, а если удалили последний в ленте — предыдущий; удалили всё — назад в сетку
    function removeCurrent() {
        const i = current
        if (!naomiGallery.remove(i)) return
        if (count === 0) { closeViewer(); return }
        const j = Math.min(i, count - 1)
        pager.positionViewAtIndex(j, ListView.Beginning)
        pager.at = j
    }
    function backKind() { return viewing ? "page" : "" }
    function backBegin() { viewAx.dragBegin() }
    function backMove(dx) { viewAx.dragMove(-dx) }
    function backEnd(vx) {
        if (viewAx.decide(-vx) !== 0) viewAx.goTo(1, 160, false)
        else closeViewer()
    }
    function back() {
        if (!viewing) return false
        closeViewer()
        return true
    }

    Rectangle { anchors.fill: parent; color: Theme.canvas }

    Item {
        id: gridLayer
        anchors.fill: parent
        visible: viewAx.oldAlpha > 0
        opacity: viewAx.oldAlpha
        transform: Translate { x: viewAx.oldDelta }

        Item {
            id: sheets
            anchors.fill: parent
            clip: true
            GallerySheet { g: page; cols: page.cols0; isFront: page.front === 0 }
            GallerySheet { g: page; cols: page.cols1; isFront: page.front === 1 }
        }

        // прокрутка — общая; сама ничего не рисует, листы читают её contentY
        Scroll {
            id: sc
            anchors.fill: parent
            contentHeight: page.fullHeight(page.cols)
            interactive: !pinch.active && page.target === 0 && !homeEdge && contentHeight > height + 1
            Item {   // жесты — поверх прокрутки
                parent: sc
                anchors.fill: parent
                z: 900
                // расстояние между пальцами — по их положению с начала жеста (activeScale), середина — centroid
                PinchHandler {
                    id: pinch
                    target: null
                    minimumPointCount: 2
                    maximumPointCount: 2
                    rotationAxis.enabled: false
                    onActiveChanged: { if (active) page.pinchBegin(); else page.pinchEnd() }
                    onActiveScaleChanged: if (active) page.pinchMove(activeScale, centroid.position.x, centroid.position.y)
                }
                TapHandler {
                    enabled: page.target === 0
                    onTapped: (pt) => page.openViewer(page.indexAt(pt.position.x, pt.position.y))
                }
            }
        }

        // шапка — поверх плиток: под ней они размыты, как в «Фото» на iPhone (просьба владельца 2 декабря 2026).
        // Размытие настоящее, с радиусом, растущим кверху (Naomi.Ui EdgeBlur): у нижнего края полосы плитки резкие.
        // Прежние попытки: чёрный градиент; размытая картинка поверх резкой через маску — давала белёсую пелену.
        // Поверх — лёгкое затемнение (до 0,3): на iPhone так же, и белые буквы читаются на светлом снимке.
        EdgeBlur {
            id: blurStrip
            width: parent.width
            height: page.topPad + 26
            visible: page.count > 0 && gridLayer.visible
            source: sheets
            radius: 34
        }
        Rectangle {
            width: parent.width
            height: blurStrip.height
            gradient: Gradient {
                GradientStop { position: 0; color: Qt.rgba(0, 0, 0, 0.3) }
                GradientStop { position: 1; color: "transparent" }
            }
        }
        SetHead {
            x: Theme.pageMargin
            y: Theme.statusBarHeight + Theme.headTop
            width: parent.width - 2 * Theme.pageMargin
            title: Lang.t("Медиатека", "Library")
            note: page.count + " " + Lang.n(page.count, "объект", "объекта", "объектов", "Item", "Items")
        }
        Text {
            visible: page.count === 0 && !naomiGallery.busy
            anchors.centerIn: parent
            width: parent.width - 2 * Theme.margin
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: Lang.t("Здесь появятся фото и видео из папок Pictures и Videos",
                         "Photos and videos from the Pictures and Videos folders will show up here")
            font.family: Theme.soft
            font.variableAxes: Theme.softAxes
            font.pixelSize: 16
            color: Theme.dim
        }
    }

    Item {
        id: viewLayer
        anchors.fill: parent
        visible: page.viewing && viewAx.newAlpha > 0
        opacity: viewAx.newAlpha
        transform: Translate { x: viewAx.newDelta }
        Rectangle { anchors.fill: parent; color: Theme.canvas }

        ListView {
            id: pager
            property int at: 0          // объект на экране
            anchors.fill: parent
            orientation: ListView.Horizontal
            snapMode: ListView.SnapOneItem
            boundsBehavior: Flickable.DragOverBounds
            highlightMoveDuration: 0
            interactive: !edge.active && !page.scrubbing   // палец у левого края — это жест «назад» оболочки, не листание
            spacing: 14
            cacheBuffer: Math.round(width) + 14      // соседние снимки готовы заранее
            model: page.viewing ? page.count : 0
            onContentXChanged: {
                const i = indexAt(contentX + width / 2, height / 2)
                if (i >= 0) at = i
            }
            delegate: Item {
                id: slide
                required property int index
                readonly property bool video: page.rev >= 0 && naomiGallery.video(index)
                width: pager.width; height: pager.height
                Image {
                    id: photo
                    anchors.fill: parent
                    visible: !slide.video
                    source: slide.video || page.rev < 0 ? "" : naomiGallery.url(slide.index)
                    // читается сразу под размер экрана: снимок в 50 мегапикселей память не занимает
                    sourceSize: Qt.size(Math.round(pager.width * naomiDensity), Math.round(pager.height * naomiDensity))
                    fillMode: Image.PreserveAspectFit
                    autoTransform: true
                    asynchronous: true
                    smooth: true
                }
                // видео: файл открыт, пока объект в ленте (он и два соседних); идёт — только на экране
                readonly property bool here: slide.video && page.viewing && page.open && pager.at === slide.index
                onHereChanged: if (!here) film.playing = false
                VideoView {
                    id: film
                    anchors.fill: parent
                    visible: slide.video
                    source: slide.video && page.rev >= 0 ? naomiGallery.url(slide.index) : ""
                    TapHandler { enabled: slide.video && !film.failed; onTapped: film.playing = !film.playing }
                }
                // большой значок «пуск» посреди кадра, пока видео стоит
                Rectangle {
                    visible: slide.video && !film.failed && film.duration > 0
                    anchors.centerIn: parent
                    width: 76; height: 76; radius: 38
                    color: Qt.rgba(0, 0, 0, 0.45)
                    opacity: film.playing ? 0 : 1
                    Behavior on opacity { NumberAnimation { duration: 160 } }
                    Text {
                        anchors.centerIn: parent
                        text: "play_arrow"
                        font.family: "Material Symbols Rounded"; font.pixelSize: 46
                        font.variableAxes: ({ "FILL": 1, "wght": 400, "opsz": 48 })
                        renderType: Text.NativeRendering
                        color: Theme.text
                    }
                }
                // низ: пуск/пауза, прошло, полоса времени, всего
                Item {
                    id: bar
                    visible: slide.video && !film.failed && film.duration > 0
                    anchors.left: parent.left; anchors.right: parent.right
                    anchors.leftMargin: Theme.margin - 6
                    anchors.rightMargin: Theme.margin + 56      // справа — корзина
                    anchors.bottom: parent.bottom; anchors.bottomMargin: 36
                    height: 52
                    function clock(ms) {
                        const s = Math.floor(ms / 1000), m = Math.floor(s / 60), r = s % 60
                        return m + ":" + (r < 10 ? "0" : "") + r
                    }
                    Rectangle { anchors.fill: parent; radius: 26; color: Qt.rgba(0, 0, 0, 0.45) }
                    PointHandler { onActiveChanged: page.scrubbing = active }
                    Item {
                        id: playKey
                        width: 52; height: 52
                        Text {
                            anchors.centerIn: parent
                            text: film.playing ? "pause" : "play_arrow"
                            font.family: "Material Symbols Rounded"; font.pixelSize: 28
                            font.variableAxes: ({ "FILL": 1, "wght": 400, "opsz": 24 })
                            renderType: Text.NativeRendering
                            color: Theme.text
                        }
                        TapHandler { margin: 6; onTapped: film.playing = !film.playing }
                    }
                    Text {
                        id: nowText
                        anchors.left: playKey.right
                        anchors.verticalCenter: parent.verticalCenter
                        text: bar.clock(line.live >= 0 ? line.live * film.duration : film.position)
                        font.family: Theme.sans; font.pixelSize: 14
                        font.features: ({ "tnum": 1 })
                        color: Theme.text
                    }
                    Text {
                        id: allText
                        anchors.right: parent.right; anchors.rightMargin: 18
                        anchors.verticalCenter: parent.verticalCenter
                        text: bar.clock(film.duration)
                        font.family: Theme.sans; font.pixelSize: 14
                        font.features: ({ "tnum": 1 })
                        color: Theme.muted
                    }
                    NSlider {
                        id: line
                        anchors.left: nowText.right; anchors.leftMargin: 12
                        anchors.right: allText.left; anchors.rightMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        value: film.duration > 0 ? film.position / film.duration : 0
                        onMoved: (v) => film.seek(Math.round(v * film.duration))
                    }
                }
                Spinner { anchors.centerIn: parent; visible: !slide.video && photo.status === Image.Loading }
                Column {
                    visible: (slide.video && film.failed) || (!slide.video && photo.status === Image.Error)
                    anchors.centerIn: parent
                    width: parent.width - 2 * Theme.margin
                    spacing: 10
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: slide.video ? "videocam_off" : "broken_image"
                        font.family: "Material Symbols Rounded"; font.pixelSize: 64
                        color: Theme.dim
                    }
                    Text {
                        width: parent.width
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        text: slide.video ? Lang.t("Видео не открылось", "The video did not open")
                                          : Lang.t("Снимок не открылся", "The picture did not open")
                        font.family: Theme.soft
                        font.variableAxes: Theme.softAxes
                        font.pixelSize: 16
                        color: Theme.muted
                    }
                }
            }
        }

        // полоса жеста «назад» (30 dp, как зона в ShellView): пока палец в ней, лента не листается — иначе она
        // забирала жест себе и вместо возврата в сетку листала на снимок назад
        Item {
            width: 30; height: parent.height
            PointHandler { id: edge }
        }

        // справа внизу — удалить файл: сразу и навсегда, без вопроса. Круг с тёмной подложкой — виден на любом снимке
        Item {
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.rightMargin: Theme.margin - 6
            anchors.bottomMargin: 36
            width: 52; height: 52
            Rectangle {
                anchors.fill: parent; radius: width / 2
                color: Qt.rgba(0, 0, 0, 0.45)
                scale: delTap.pressed ? 0.88 : 1
                Behavior on scale { NumberAnimation { duration: 90 } }
                Text {
                    anchors.centerIn: parent
                    text: "delete"
                    font.family: "Material Symbols Rounded"; font.pixelSize: 26
                    color: Theme.text
                }
            }
            TapHandler { id: delTap; margin: 8; onTapped: page.removeCurrent() }
        }

        // сверху по центру — когда снято. Снимок под надписью не затемнён и не размыт (просьба владельца 2 декабря
        // 2026: на фотографии эффектов нет) — у букв только тонкая тёмная кромка, чтобы читались на светлом
        Column {
            id: info
            readonly property date when: new Date(page.rev >= 0 && page.viewing ? naomiGallery.time(page.current) : 0)
            anchors.horizontalCenter: parent.horizontalCenter
            y: Theme.statusBarHeight + 4
            spacing: 1
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: Lang.en ? Lang.date(info.when) + ", " + info.when.getFullYear()
                              : Lang.date(info.when) + " " + info.when.getFullYear()
                font.family: Theme.soft
                font.variableAxes: Theme.softAxes
                font.pixelSize: 17
                font.weight: Font.Medium
                color: Theme.text
                style: Text.Outline; styleColor: Qt.rgba(0, 0, 0, 0.35)
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: Qt.formatTime(info.when, "HH:mm")
                font.family: Theme.soft
                font.variableAxes: Theme.softAxes
                font.pixelSize: 14
                color: Theme.muted
                style: Text.Outline; styleColor: Qt.rgba(0, 0, 0, 0.35)
            }
        }
    }
}
