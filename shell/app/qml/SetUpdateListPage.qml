// «Обновления» → «Что нового» и «Известия Nura» (mode: "list" | "news"). Пакеты собраны по программам (исходный
// пакет): одна строка на программу, янтарная пометка — важное (загрузка, сеть) или пробная версия. Внизу «Известий»
// — выключатель автопроверки: раз в сутки служба только смотрит, есть ли обновления, и ничего не ставит.
import QtQuick
import Naomi.Ui

SetPage {
    id: page
    property string mode: "list"
    back: Lang.t("обновления", "updates")
    readonly property var u: naomiPhone.update
    readonly property var groups: {
        const by = {}, out = []
        for (const p of u.packages) {
            let g = by[p.origin]
            if (!g) { g = by[p.origin] = { name: p.origin, from: "", to: "", n: 0, important: false, pre: false }; out.push(g) }
            g.n++
            if (p.name === p.origin || g.to === "") { g.from = p.from; g.to = p.to }
            g.important = g.important || p.important
            g.pre = g.pre || p.pre
        }
        return out
    }
    title: mode === "news" ? Lang.t("Известия", "News") : Lang.t("Что нового", "What's new")
    note: mode === "news" ? Lang.t("Nura edge · сообщения о поломках", "Nura edge · breakage reports")
                          : groups.length + " " + Lang.n(groups.length, "программа", "программы", "программ", "app", "apps") + " · "
                            + u.count + " " + Lang.n(u.count, "пакет", "пакета", "пакетов", "package", "packages")
    noteColor: mode === "list" && u.count > 0 ? Theme.amber : Theme.muted

    component Entry: Item {
        id: e
        property string head
        property string tag
        property bool lit: false
        property string sub
        width: parent ? parent.width : 0
        height: col.height + 24
        Rectangle { width: parent.width; height: 1; color: Theme.surfaceHigh }
        Column {
            id: col
            y: 12
            width: parent.width
            spacing: 3
            Item {
                width: parent.width
                height: name.height
                Text {
                    id: name
                    width: parent.width - tagText.width - 12
                    wrapMode: Text.Wrap
                    text: e.head
                    font.family: Theme.soft
                    font.variableAxes: Theme.softAxes
                    font.pixelSize: 19
                    color: Theme.text
                }
                Caps {
                    id: tagText
                    anchors.right: parent.right
                    anchors.baseline: name.baseline
                    text: e.tag
                    font.pixelSize: 12
                    font.letterSpacing: 1.6
                    color: e.lit ? Theme.amber : Theme.dim
                }
            }
            Text {
                width: parent.width
                visible: e.sub !== ""
                wrapMode: Text.Wrap
                text: e.sub
                font.family: Theme.soft
                font.variableAxes: Theme.softAxes
                font.pixelSize: 14
                color: Theme.muted
            }
        }
    }

    Repeater {
        model: page.mode === "list" ? page.groups : []
        delegate: Entry {
            required property var modelData
            head: modelData.name
            tag: modelData.pre ? Lang.t("пробная", "preview") : modelData.important ? Lang.t("важное", "important") : ""
            lit: true
            sub: (modelData.from !== "" ? modelData.from + " → " : Lang.t("новый · ", "new · ")) + (modelData.to !== "" ? modelData.to : Lang.t("удаляется", "removed"))
                 + " · " + modelData.n + " " + Lang.n(modelData.n, "пакет", "пакета", "пакетов", "package", "packages")
        }
    }
    Repeater {
        model: page.mode === "news" ? page.u.news : []
        delegate: Entry {
            required property var modelData
            head: modelData.title
            tag: modelData.date
            lit: modelData.fresh
        }
    }
    Entry {
        visible: page.mode === "news" && page.u.news.length === 0
        head: Lang.t("Известий нет", "No news")
        sub: Lang.t("Появятся после проверки обновлений.", "They will appear after an update check.")
    }
    SetSwitchRow {
        visible: page.mode === "news"
        title: Lang.t("Проверять раз в сутки", "Check once a day")
        sub: Lang.t("только смотрит, ничего не ставит", "only looks, installs nothing")
        on: page.u.autoCheck
        onToggled: page.u.call("SetAutoCheck", [!page.u.autoCheck])
    }
}
