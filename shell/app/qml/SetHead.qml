// Шапка страницы «Настроек»: название крупно и строка-справка под ним. Одна на все разделы.
// Кнопки «назад» нет (решение владельца, 1 декабря 2026): назад — только жест оболочки от левого края, без меток.
// Свойство back и сигнал backRequested оставлены для страниц, которые их задают; шапка их не использует.
import QtQuick
import Naomi.Ui

Item {
    id: head
    property string title
    property string note
    property color noteColor: Theme.muted
    property string back: Lang.t("настройки", "settings")
    signal backRequested()
    height: noteText.y + (note !== "" ? noteText.height : 0)

    Text {
        id: titleText
        text: head.title
        font.family: Theme.soft
        font.variableAxes: Theme.softAxes
        font.pixelSize: 40
        font.weight: Font.Medium
        color: Theme.text
    }
    Text {
        id: noteText
        y: titleText.y + titleText.height + 4
        width: parent.width
        elide: Text.ElideRight
        text: head.note
        font.family: Theme.soft
        font.variableAxes: Theme.softAxes
        font.pixelSize: 16
        color: head.noteColor
    }
}
