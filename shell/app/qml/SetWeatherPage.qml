// «Настройки» → Система → Погода: место для погоды на главном экране (Weather.qml, WeatherPanel.qml).
// Вбиваешь индекс (США, пять цифр) или название города — ниже список мест; касание строки — погода оттуда.
// По индексу первой строкой — точка самого индекса (zippopotam.us), ниже — города геокодера Open-Meteo.
// Поиск — через полсекунды после последней буквы (одноразовый таймер, только пока печатают).
import QtQuick
import Naomi.Ui

SetPage {
    id: page
    property real keyboardHeight: 0
    property var found: []
    property bool searching: false
    back: Lang.t("система", "system")
    title: Lang.t("Погода", "Weather")
    note: Weather.hasPlace ? Weather.place.name + (Weather.place.zip !== "" ? " · " + Weather.place.zip : "")
                           : Lang.t("место не задано", "no place set")
    onVisibleChanged: if (!visible) { field.text = ""; found = []; Qt.inputMethod.hide() }

    function pick(p) {
        Qt.inputMethod.hide()
        field.focus = false
        Weather.choose(p)
        field.text = ""
        found = []
        wait.stop()
    }

    Timer {
        id: wait
        interval: 500
        onTriggered: {
            page.searching = true
            Weather.search(field.text, list => { page.found = list; page.searching = false })
        }
    }

    SetInfo {
        key: Lang.t("Сейчас", "Now")
        value: !Weather.hasPlace ? "—"
             : Weather.data ? Weather.deg(Weather.data.t) + " · " + Weather.sky(Weather.data.code, Weather.data.day)
             : Lang.t("загружаю…", "loading…")
    }
    Item { width: 1; height: 18 }

    Repeater {
        model: page.found
        delegate: SetRow {
            required property var modelData
            required property int index
            line: index > 0
            chevron: false
            height: 64
            icon: "location_on"
            title: modelData.name
            value: modelData.where
            onOpened: page.pick(modelData)   // строка исчезнет вместе со списком: дальше делает страница
        }
    }
    Caps {
        visible: field.text.trim().length >= 2 && !page.searching && !wait.running && page.found.length === 0
        text: Lang.t("ничего не нашлось", "nothing found")
        font.pixelSize: 12
        color: Theme.dim
        height: 40
    }
    Item { width: 1; height: 10 }

    Rectangle {
        width: parent.width
        height: 54
        radius: 16
        color: "#26251f"
        border.width: 1
        border.color: field.activeFocus ? Theme.amberEdge : "transparent"
        TextInput {
            id: field
            anchors.fill: parent
            anchors.leftMargin: 14; anchors.rightMargin: 14
            verticalAlignment: TextInput.AlignVCenter
            clip: true
            font.family: Theme.soft
            font.variableAxes: Theme.softAxes
            font.pixelSize: 18
            color: Theme.text
            selectionColor: Theme.amberEdge
            inputMethodHints: Qt.ImhNoPredictiveText
            onTextChanged: { page.found = []; wait.restart() }
            onAccepted: { wait.stop(); wait.triggered() }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                visible: field.text === ""
                text: Lang.t("индекс или город", "zip code or city")
                font.family: Theme.soft
                font.variableAxes: Theme.softAxes
                font.pixelSize: 15
                color: Theme.dim
            }
        }
        TapHandler { onTapped: { field.forceActiveFocus(); Qt.inputMethod.show() } }
    }
    Item { width: 1; height: Math.max(0, page.keyboardHeight - 20) }
}
