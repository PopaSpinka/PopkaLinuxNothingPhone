// Горизонтальная лента (карусель карточек) с тем же краем, что у ListScroll: за край содержимое не едет и после
// броска не «отстреливает» — лента целиком сдвигается тугой «резинкой» за пальцем (как в iOS) и возвращается пружиной
// без колебаний. Бросок, дошедший до края, просто останавливается. Правило проекта: штатный отскок Flickable
// (boundsBehavior по умолчанию) в оболочке не используется нигде — CLAUDE.md, «Списки и прокрутка».
import QtQuick

ListView {
    id: f
    orientation: ListView.Horizontal
    readonly property real rubber: band.value      // сдвиг ленты за краем, точки: плюс — оттянута вправо у начала
    boundsBehavior: Flickable.DragOverBounds
    boundsMovement: Flickable.StopAtBounds
    transform: Translate { x: f.rubber }
    // возврат из-за края у самого Flickable — мгновенный (см. ListScroll)
    rebound: Transition { NumberAnimation { properties: "x,y"; duration: 1 } }
    function stretch(v) {
        const w = Math.max(1, width), a = Math.abs(v)
        return (v < 0 ? -1 : 1) * (1 - 1 / (a * 0.55 / w + 1)) * w
    }
    function unstretch(v) {
        const w = Math.max(1, width), a = Math.min(Math.abs(v), w * 0.98)
        return (v < 0 ? -1 : 1) * (1 / (1 - a / w) - 1) * w / 0.55
    }
    // коснулись, пока резинка возвращалась: она замирает под пальцем и тянется дальше с этого места (как ListScroll)
    property real held: 0
    onHorizontalOvershootChanged: if (dragging) band.jump(stretch(held - horizontalOvershoot))
    onContentXChanged: if (dragging && held !== 0 && horizontalOvershoot === 0) { held = 0; band.to(0) }
    onDraggingChanged: if (!dragging) { held = 0; band.to(0) }
    Item {
        parent: f
        anchors.fill: parent
        z: 1000
        PointHandler {
            onActiveChanged: {
                if (active) {
                    if (Math.abs(band.value) < 0.5) { f.held = 0; return }
                    f.held = f.unstretch(band.value)
                    band.jump(band.value)
                } else if (!f.dragging && f.held !== 0) {
                    f.held = 0; band.to(0)
                }
            }
        }
    }
    Spring { id: band; parent: f; response: 0.42; damping: 1; epsilon: 0.05 }
}
