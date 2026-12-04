// Лист снизу окна браузера: вопрос сайта (alert / confirm / prompt), «уйти со страницы?», просьба о разрешении.
// Вместо серых окон движка «как на компьютере». Вопросы встают в очередь; ответ — через done(ok, text).
import QtQuick
import Naomi.Ui

Item {
    id: sheet
    anchors.fill: parent
    visible: current !== null
    property real bottomGap: 0          // зона жеста или клавиатура
    property var queue: []
    property var current: null          // { site, message, ok, cancel, input, text, done }

    function ask(q) {
        if (current === null) show(q)
        else queue = queue.concat([q])
    }
    function show(q) {
        current = q
        if (q.input) {
            field.text = q.text || ""
            field.forceActiveFocus()
            field.selectAll()
            Qt.inputMethod.show()
        }
    }
    function answer(ok) {
        const q = current
        const text = field.text
        if (q.input)
            Qt.inputMethod.hide()
        current = null
        q.done(ok, text)
        if (queue.length > 0) {
            const next = queue[0]
            queue = queue.slice(1)
            show(next)
        }
    }

    Rectangle { anchors.fill: parent; color: "#000000"; opacity: 0.55 }
    MouseArea { anchors.fill: parent }   // касания мимо листа — не странице

    Rectangle {
        id: card
        anchors.left: parent.left; anchors.right: parent.right
        anchors.bottom: parent.bottom; anchors.bottomMargin: sheet.bottomGap
        anchors.margins: 10
        height: body.implicitHeight + 36
        radius: 22
        color: Theme.surface

        Column {
            id: body
            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
            anchors.margins: 20
            anchors.topMargin: 18
            spacing: 12
            Text {
                width: parent.width
                visible: text !== ""
                text: sheet.current ? sheet.current.site : ""
                elide: Text.ElideRight
                font.family: Theme.sans; font.pixelSize: 13
                color: Theme.dim
            }
            Flickable {
                width: parent.width
                height: Math.min(message.implicitHeight, 280)
                contentHeight: message.implicitHeight
                clip: true
                visible: message.text !== ""
                Text {
                    id: message
                    width: parent.width
                    text: sheet.current ? sheet.current.message : ""
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    font.family: Theme.sans; font.pixelSize: 17
                    lineHeight: 1.25
                    color: Theme.text
                }
            }
            Rectangle {
                width: parent.width
                height: 46
                radius: 12
                color: Theme.canvas
                visible: sheet.current !== null && !!sheet.current.input
                TextInput {
                    id: field
                    anchors.fill: parent
                    anchors.leftMargin: 14; anchors.rightMargin: 14
                    verticalAlignment: TextInput.AlignVCenter
                    clip: true
                    font.family: Theme.sans; font.pixelSize: 16
                    color: Theme.text
                    selectionColor: Theme.amberEdge
                    selectedTextColor: Theme.text
                    onAccepted: sheet.answer(true)
                }
            }
            Row {
                anchors.right: parent.right
                spacing: 8
                SheetButton {
                    visible: sheet.current !== null && sheet.current.cancel !== ""
                    label: sheet.current ? sheet.current.cancel : ""
                    onTapped: sheet.answer(false)
                }
                SheetButton {
                    strong: true
                    label: sheet.current ? sheet.current.ok : ""
                    onTapped: sheet.answer(true)
                }
            }
        }
    }

    component SheetButton: Rectangle {
        id: button
        property string label
        property bool strong: false
        signal tapped()
        width: Math.max(88, name.implicitWidth + 36)
        height: 44
        radius: 22
        color: strong ? Theme.amber : Theme.surfaceHigh
        Text {
            id: name
            anchors.centerIn: parent
            text: button.label
            font.family: Theme.sans; font.pixelSize: 16
            color: button.strong ? Theme.canvas : Theme.text
        }
        TapHandler { onTapped: button.tapped() }
    }
}
