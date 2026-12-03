// Прокрутка страницы — одна на все экраны: Flickable с инерцией как у UIScrollView в iOS.
// Зачем своя: у Flickable инерция с постоянным замедлением (скорость падает по прямой) — бросок короткий и в конце
// обрывается. В iOS скорость убывает по экспоненте: каждую миллисекунду умножается на 0,998
// (UIScrollView.DecelerationRate.normal) — страница едет дальше и останавливается плавно; путь броска ≈ скорость × 0,5 с.
// Палец ведёт сам Flickable (порог начала, сопротивление за краем); после отпускания едем сами:
//   бросок — экспонента от скорости пальца (по его последним 100 мс);
//   доехали до края на ходу — отскок: критически затухающая пружина к краю с той же скоростью;
//   отпустили за краем — возврат Flickable (rebound).
// Считается точными формулами от шага кадра — одинаково при 60 и 120 Гц. Касание останавливает движение.
// Замена на экране: Flickable { … } → Scroll { … }; свойства и содержимое те же. Прокрутка — по вертикали.
import QtQuick

Flickable {
    id: f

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
    rebound: Transition { NumberAnimation { properties: "x,y"; duration: 420; easing.type: Easing.OutCubic } }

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
                    return
                }
                f.homeEdge = false
                if (!f.dragging && !frames.running && (f.contentY < f.minY || f.contentY > f.maxY)) {
                    f.returnToBounds()   // остановили посреди отскока и отпустили
                }
            }
        }
    }
}
