// Лист плиток «Галереи» (GalleryPage.qml — там же описан переход между двумя листами). Рисует только плитки рядом
// с экраном: элементов постоянное число (slots), каждый показывает объект с номером, равным его номеру по модулю
// slots, — при прокрутке на ряд меняется содержимое одного ряда элементов. Сам не прокручивается и касаний не берёт.
import QtQuick
import Naomi.Ui

Item {
    id: sheet
    required property Item g            // страница галереи
    property int cols: 3
    property bool isFront: false
    readonly property real contentY: isFront ? g.scrollY : g.yBack
    readonly property real cell: g.width / cols
    // запас сверху и снизу: в переходе лист бывает сжат (до ¾) — на экран попадает больше рядов
    readonly property int rowsShown: Math.ceil(g.height * 1.7 / cell) + 2
    readonly property int slots: rowsShown * cols
    readonly property int first: Math.floor((contentY - g.topPad - g.height * 0.35) / cell) * cols
    // в переходе: нынешний лист — от 1 до размера плитки следующего, следующий — от размера нынешнего до 1
    readonly property real other: g.target > 0 ? g.target : g.cols
    readonly property real k: isFront ? 1 + g.t * (g.cols / other - 1)
                                      : other / g.cols + g.t * (1 - other / g.cols)
    readonly property point pin: isFront ? g.pf : g.pb
    width: g.width; height: g.height
    z: isFront ? 1 : 0
    visible: isFront || g.target > 0
    opacity: isFront ? 1 - g.t : 1
    transform: [
        Scale { origin.x: sheet.pin.x; origin.y: sheet.pin.y; xScale: sheet.k; yScale: sheet.k },
        Translate {
            x: g.target > 0 ? g.pf.x + (g.pb.x - g.pf.x) * g.t - sheet.pin.x : 0
            y: g.target > 0 ? g.pf.y + (g.pb.y - g.pf.y) * g.t - sheet.pin.y : 0
        }
    ]
    Item {
        y: g.topPad - sheet.contentY
        Repeater {
            model: sheet.slots
            Item {
                id: tile
                required property int index
                readonly property int at: sheet.first + ((index - sheet.first) % sheet.slots + sheet.slots) % sheet.slots
                readonly property bool has: at >= 0 && at < g.count
                readonly property bool video: has && g.rev >= 0 && naomiGallery.video(at)
                visible: has
                x: (at % sheet.cols) * sheet.cell
                y: Math.floor(at / sheet.cols) * sheet.cell
                width: sheet.cell; height: sheet.cell
                Rectangle {
                    anchors.fill: parent; anchors.margins: 1
                    color: Theme.surface
                }
                Image {
                    anchors.fill: parent; anchors.margins: 1
                    source: tile.has && g.rev >= 0 ? naomiGallery.thumb(tile.at) : ""
                    sourceSize: Qt.size(384, 384)
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    smooth: true
                }
                Text {
                    // видео: значок «пуск» в левом нижнем углу плитки, поверх первого кадра
                    visible: tile.video
                    anchors.left: parent.left; anchors.bottom: parent.bottom
                    anchors.leftMargin: 5; anchors.bottomMargin: 3
                    text: "play_arrow"
                    font.family: "Material Symbols Rounded"
                    font.pixelSize: Math.round(sheet.cell * 0.24)
                    font.variableAxes: ({ "FILL": 1, "wght": 400, "opsz": 24 })
                    renderType: Text.NativeRendering
                    color: Theme.text
                    style: Text.Outline; styleColor: Qt.rgba(0, 0, 0, 0.45)
                }
            }
        }
    }
}
