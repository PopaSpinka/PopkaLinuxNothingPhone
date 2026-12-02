// «Настройки» → Система → Язык: язык оболочки (Naomi.Ui Lang, docs/LANG.md). Касание строки меняет язык сразу,
// без перезапуска: все надписи написаны через Lang.t и пересчитываются сами. Список — Lang.list.
import QtQuick
import Naomi.Ui

SetPage {
    id: page
    back: Lang.t("система", "system")
    title: Lang.t("Язык", "Language")
    note: Lang.name

    Repeater {
        model: Lang.list
        delegate: SetRow {
            required property var modelData
            required property int index
            readonly property bool current: Lang.code === modelData.code
            line: index > 0
            chevron: false
            height: 64
            icon: current ? "check" : "language"
            title: modelData.name
            value: current ? Lang.t("выбран", "selected") : modelData.note
            lit: current
            onOpened: Lang.set(modelData.code)
        }
    }
}
