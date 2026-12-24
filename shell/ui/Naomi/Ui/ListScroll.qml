// Список с прокруткой как у Scroll (инерция и отскок как у UIScrollView в iOS — см. Scroll.qml, расчёт тот же), но на
// ListView: для длинных лент, где строки создаются только на виду (сотни строк).
// Отличие от Scroll — край. За край содержимое само не едет (boundsMovement: StopAtBounds): список целиком сдвигается
// «резинкой», как в iOS — чем дальше палец, тем туже: сдвиг = (1 − 1/(путь·0,55/высота + 1))·высота. Отпустили —
// пружина без колебаний возвращает на место. rubber — этот сдвиг (тем, кто рисует что-то поверх списка);
// pullReleased(путь) — отпустили оттянутый вниз у начала список (обновить ленту).
import QtQuick

ListView {
    id: f

    readonly property real rubber: band.value      // сдвиг списка за краем, точки: плюс — оттянут вниз у начала
    signal pullReleased(real distance)             // distance — как далеко за начало ушёл палец (по счёту Flickable)
    // то же, но когда список уже вернулся на место: тяжёлую работу (обновить ленту) начинать отсюда, чтобы она не
    // шла вместе с возвратом
    signal pullSettled(real distance)
    property real pulled: 0
    property real settleWith: 0
    boundsMovement: Flickable.StopAtBounds
    transform: Translate { y: f.rubber }
    function stretch(v) {
        const h = Math.max(1, height), a = Math.abs(v)
        return (v < 0 ? -1 : 1) * (1 - 1 / (a * 0.55 / h + 1)) * h
    }
    // путь пальца, которому отвечает сдвиг v (обратное к stretch)
    function unstretch(v) {
        const h = Math.max(1, height), a = Math.min(Math.abs(v), h * 0.98)
        return (v < 0 ? -1 : 1) * (1 / (1 - a / h) - 1) * h / 0.55
    }
    // Коснулись, пока резинка ещё возвращалась: она замирает под пальцем, и новая оттяжка продолжается с этого
    // места (held — путь, которому отвечает застигнутый сдвиг). Раньше сдвиг при новом касании сбрасывался скачком:
    // лента «телепортировалась» (замечание владельца 8 декабря 2026)
    property real held: 0
    function catchBand() {
        if (Math.abs(band.value) < 0.5) { held = 0; return }
        held = unstretch(band.value)
        band.jump(band.value)
    }
    onVerticalOvershootChanged: {
        if (!dragging) return
        pulled = -verticalOvershoot
        band.jump(stretch(held + pulled))
    }
    Spring {
        id: band; parent: f; response: 0.42; damping: 1; epsilon: 0.05
        onSettled: if (f.settleWith > 0) { const d = f.settleWith; f.settleWith = 0; f.pullSettled(d) }
    }

    property real decelerationRate: 0.998   // доля скорости, что остаётся через 1 мс (iOS: normal 0,998, fast 0,99)
    property real stopSpeed: 8              // точек/с: медленнее — приехали
    property real bounceResponse: 0.42      // с: отскок от края (пружина без колебаний)
    readonly property bool coasting: frames.running   // едет по инерции или отскакивает

    readonly property real minY: originY - topMargin
    readonly property real maxY: Math.max(minY, originY + contentHeight - height + bottomMargin)

    // Палец начал в нижней полосе экрана (30 точек — зона жеста «домой» оболочки, ShellView): это жест «домой»,
    // страница под ним не прокручивается. Без этого длинная страница (галерея) забирала жест себе и ехала, а домой
    // не уходило (замечание владельца 2 декабря 2026). Кто задаёт interactive сам, должен учесть homeEdge.
    property bool homeEdge: false
    readonly property real homeZone: 30
    // помещается целиком — страница стоит: не тянется и не пружинит (просьба владельца, 1 декабря 2026)
    interactive: contentHeight > height + 1 && !homeEdge
    flickableDirection: Flickable.VerticalFlick
    boundsBehavior: Flickable.DragOverBounds
    // свой бросок Flickable не нужен: гасим его сразу (и отменяем в onFlickStarted)
    flickDeceleration: 1000000
    maximumFlickVelocity: 100000
    // Возврат из-за края у самого Flickable — мгновенный: на экране его всё равно нет (край рисует резинка), а пока
    // он шёл 0,42 с, новое касание заставало «остаток» оттяжки и резинка прыгала вниз на эту величину
    rebound: Transition { NumberAnimation { properties: "x,y"; duration: 1 } }

    // остановить движение (касание, смена содержимого)
    function halt() {
        frames.stop()
        d.samples = []
    }

    QtObject {
        id: d
        property real v: 0            // точек/с; плюс — contentY растёт
        property bool spring: false   // отскок от края
        property real edge: 0
        property var samples: []      // {t, y} за последние 100 мс ведения пальцем

        function release() {
            const now = Date.now()
            const s = samples.filter(p => now - p.t <= 100)
            samples = []
            if (f.contentY < f.minY || f.contentY > f.maxY)
                return   // отпустили за краем — вернёт Flickable
            // палец замер перед отпусканием (последний сдвиг старше 50 мс) — броска нет
            if (s.length < 2 || now - s[s.length - 1].t > 50)
                return
            const dt = (s[s.length - 1].t - s[0].t) / 1000
            if (dt <= 0)
                return
            v = (s[s.length - 1].y - s[0].y) / dt
            if (Math.abs(v) < 60)
                return
            spring = false
            frames.restart()
        }

        function step(dt) {
            if (dt <= 0)
                return
            dt = Math.min(dt, 0.05)   // провал кадров — не прыгать
            if (!spring) {
                // v(t) = v₀·rᵗ (t в мс): путь за шаг — интеграл, не v·dt
                const k = Math.pow(f.decelerationRate, dt * 1000)
                let y = f.contentY + v * (k - 1) / (1000 * Math.log(f.decelerationRate))
                v *= k
                if (y < f.minY || y > f.maxY) {
                    edge = y < f.minY ? f.minY : f.maxY
                    spring = true
                } else if (Math.abs(v) < f.stopSpeed) {
                    f.contentY = Math.round(y)
                    frames.stop()
                    return
                }
                f.contentY = y
                return
            }
            // x(t) = (x₀ + c·t)·e^(−ωt), c = v₀ + ω·x₀ — пружина без колебаний
            const w = 2 * Math.PI / f.bounceResponse
            const x0 = f.contentY - edge
            const c = v + w * x0
            const e = Math.exp(-w * dt)
            const x = (x0 + c * dt) * e
            v = (c - w * (x0 + c * dt)) * e
            if (Math.abs(x) < 0.5 && Math.abs(v) < f.stopSpeed) {
                f.contentY = edge
                frames.stop()
                return
            }
            f.contentY = edge + x
        }
    }

    FrameAnimation {
        id: frames
        onTriggered: d.step(frameTime)
    }

    onContentYChanged: {
        if (!dragging)
            return
        // поймали резинку и повели список от края — резинка плавно уходит сама
        if (held !== 0 && verticalOvershoot === 0) { held = 0; band.to(0) }
        const now = Date.now()
        d.samples.push({ t: now, y: contentY })
        if (d.samples.length > 40)
            d.samples.shift()
    }
    onDraggingChanged: {
        if (dragging) {
            frames.stop()
            d.samples = [{ t: Date.now(), y: contentY }]
        } else {
            if (pulled > 0) { settleWith = pulled; pullReleased(pulled) }
            pulled = 0
            held = 0
            band.to(0)
            d.release()
        }
    }
    onFlickStarted: cancelFlick()
    onContentHeightChanged: if (frames.running && d.spring) halt()

    // касание останавливает движение сразу (и до того, как Flickable признает жест); слой — поверх содержимого,
    // событий не забирает (пассивный захват)
    Item {
        parent: f
        anchors.fill: parent
        z: 1000
        PointHandler {
            onActiveChanged: {
                if (active) {
                    f.homeEdge = f.Window.window !== null && point.scenePosition.y > f.Window.height - f.homeZone
                    f.halt()
                    f.catchBand()
                    return
                }
                f.homeEdge = false
                if (!f.dragging && f.held !== 0) { f.held = 0; band.to(0) }   // коснулись и отпустили, не ведя
                if (!f.dragging && !frames.running && (f.contentY < f.minY || f.contentY > f.maxY)) {
                    f.returnToBounds()   // остановили посреди отскока и отпустили
                }
            }
        }
    }
}
