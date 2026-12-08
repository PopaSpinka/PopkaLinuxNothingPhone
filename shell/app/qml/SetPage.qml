// Каркас страницы раздела «Настроек». Правило владельца (1 декабря 2026): сверху — название и справка «для вида»,
// всё нажимаемое — внизу, под большим пальцем. Поэтому содержимое прижато к низу экрана; если его больше, чем
// помещается, страница прокручивается, а если помещается — стоит на месте (Naomi.Ui Scroll). «‹ назад» — сверху, но у оболочки есть жест «назад» от края.
import QtQuick
import Naomi.Ui

Item {
    id: page
    property string title
    property string note            // строка под названием
    property alias noteColor: head.noteColor
    property string back: Lang.t("настройки", "settings")
    signal backRequested()
    default property alias content: body.data
    // длинная страница открывается долистанной до низа: нажимаемое — под пальцем, справка — выше («Система»)
    // Высота досчитывается уже после показа (сведения приходят замером), поэтому низ держится, пока палец не тронул.
    property bool fromBottom: false
    property bool stuck: false
    onVisibleChanged: if (visible && fromBottom) { stuck = true; sc.contentY = sc.maxY }

    Rectangle { anchors.fill: parent; color: Theme.canvas }
    Scroll {
        id: sc
        anchors.fill: parent
        anchors.topMargin: Theme.statusBarHeight
        onMaxYChanged: if (page.stuck) contentY = maxY
        onMovementStarted: page.stuck = false
        clip: true   // длинная страница («Система», 7 декабря 2026): прокрученное не залезает под строку состояния
        contentHeight: Math.max(height, body.y + body.height + 40)
        SetHead {
            id: head
            x: Theme.pageMargin
            y: Theme.headTop
            width: page.width - 2 * Theme.pageMargin
            title: page.title
            note: page.note
            back: page.back
            onBackRequested: page.backRequested()
        }
        Column {
            id: body
            x: Theme.pageMargin
            width: page.width - 2 * Theme.pageMargin
            y: Math.max(head.y + head.height + 28, sc.height - height - 40)
        }
    }
}
