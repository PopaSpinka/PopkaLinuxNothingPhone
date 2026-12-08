// «Настройки» → Система → Обновления (макет 05 «Число», docs/mockups/update-mockups.html; правила — docs/UPDATE.md).
// Обновляется вся система, кроме ядра: ядро закреплено и ставится с Mac (docs/KERNEL.md), здесь о новом ядре только
// сообщается. Всю работу делает служба naomid (объект Update) и её скрипт naomi-update: страница только просит.
// «Установить», «Перезагрузить» и «Вернуть как было» — со второго касания (первое меняет надпись и ждёт 4 с).
import QtQuick
import Naomi.Ui

SetPage {
    id: page
    signal listRequested()
    signal newsRequested()
    back: Lang.t("система", "system")

    readonly property var u: naomiPhone.update
    readonly property bool busy: u.state === "checking" || u.state === "installing"
    readonly property bool installing: u.state === "installing"
    readonly property bool reboot: u.state === "reboot"
    readonly property bool has: u.count > 0 && !reboot
    readonly property int groups: {
        const seen = {}
        for (const p of u.packages) seen[p.origin] = true
        return Object.keys(seen).length
    }
    readonly property int freshNews: u.news.filter(n => n.fresh).length
    function day(sec) { return Lang.day(sec) }
    function clock(sec) {
        const d = new Date(sec * 1000), today = new Date()
        return d.toDateString() === today.toDateString() ? Qt.formatTime(d, "HH:mm") : day(sec)
    }

    property string armed: ""        // что ждёт второго касания: "install", "reboot", "rollback"
    function confirm(what, act) {
        if (armed === what) { armed = ""; act() }
        else { armed = what; armTimer.restart() }
    }
    Timer { id: armTimer; interval: 4000; onTriggered: page.armed = "" }

    title: Lang.t("Обновления", "Updates")
    note: u.state === "checking" ? Lang.t("проверка…", "checking…")
        : installing ? Lang.sys(u.phase || "установка") + (u.total > 0 && u.phase === "установка" ? Lang.t(" · не выключайте", " · do not power off") : "")
        : reboot ? Lang.t("нужна перезагрузка", "reboot needed")
        : u.state === "failed" ? Lang.t("не получилось", "failed")
        : has ? u.count + " " + Lang.n(u.count, "пакет", "пакета", "пакетов", "package", "packages") + (u.important > 0 ? Lang.t(" · важных: ", " · important: ") + u.important : "")
        : u.checked > 0 ? Lang.t("система свежая · проверено ", "system is up to date · checked ") + clock(u.checked) : Lang.t("ещё не проверялось", "not checked yet")
    noteColor: u.state === "failed" ? Theme.bad : busy || reboot || has ? Theme.amber : Theme.muted

    SetHeroCount {
        width: parent.width
        word: !(page.has || (page.installing && page.u.total > 0))
        big: page.installing && page.u.total > 0 ? page.u.done
           : page.has ? page.u.count
           : page.reboot ? Lang.t("Готово", "Done") : page.busy ? "…" : page.u.checked > 0 ? Lang.t("Свежая", "Up to date") : Lang.t("Проверьте", "Check")
        small: page.installing && page.u.total > 0 ? Lang.t("из ", "of ") + page.u.total : Lang.n(page.u.count, "пакет", "пакета", "пакетов", "package", "packages")
        bars: page.reboot ? [] : page.u.packages.map((p, i) => ({
            tall: p.important || p.pre,
            color: page.installing ? (i < page.u.done ? Theme.text : i === page.u.done ? Theme.amber : "#34322d")
                                   : p.important || p.pre ? Theme.amber : Theme.muted }))
        caption: page.u.state === "failed" ? Lang.sys(page.u.error)
               : page.has || page.installing ? Lang.t("высокие — важные: загрузка, сеть, пробные версии", "tall bars are the important ones: boot, network, preview versions")
               : Lang.sys(page.u.result)
        stats: page.has || page.installing
               ? [[page.u.important, Lang.t("важных", "important")], [page.groups, Lang.n(page.groups, "программа", "программы", "программ", "app", "apps")],
                  [page.u.kernelNew !== "" ? page.u.kernelNew : Lang.t("наше", "ours"), Lang.t("ядро", "kernel")]]
               : [[page.u.checked > 0 ? page.clock(page.u.checked) : "—", Lang.t("проверено", "checked")],
                  [page.u.rollbackAt > 0 ? Lang.t("есть", "yes") : Lang.t("нет", "no"), Lang.t("копия", "backup")],
                  [page.u.kernelNew !== "" ? page.u.kernelNew : page.u.kernelOurs ? Lang.t("наше", "ours") : Lang.t("чужое", "not ours"),
                   page.u.kernelNew !== "" ? Lang.t("вышло ядро", "new kernel") : Lang.t("ядро", "kernel"), !page.u.kernelOurs]]
    }
    Item { width: 1; height: 18 }
    SetRow {
        line: false
        title: Lang.t("Что нового", "What's new")
        value: page.u.count > 0 ? page.groups + " " + Lang.n(page.groups, "программа", "программы", "программ", "app", "apps") + " · "
                                  + page.u.count + " " + Lang.n(page.u.count, "пакет", "пакета", "пакетов", "package", "packages") : Lang.t("ничего", "nothing")
        lit: page.has
        onOpened: if (page.u.count > 0) page.listRequested()
    }
    SetRow {
        title: Lang.t("Известия Nura", "Nura news")
        value: page.freshNews > 0 ? Lang.t("новых: ", "new: ") + page.freshNews : Lang.t("нет свежих", "nothing new")
        lit: page.freshNews > 0
        onOpened: page.newsRequested()
    }
    SetRow {   // ядро отсюда не обновляется: tools/kernel на Mac
        chevron: false
        title: Lang.t("Ядро", "Kernel")
        warn: !page.u.kernelOurs || !page.u.kernelPinned
        value: !page.u.kernelOurs ? Lang.t("правки заряда нет", "no charge patch") : !page.u.kernelPinned ? Lang.t("не закреплено", "not pinned")
             : page.u.kernelNew !== "" ? page.u.kernelNew + Lang.t(" · пересборка на mac", " · rebuild on mac") : Lang.t("наше · правка есть", "ours · patched")
        lit: page.u.kernelNew !== ""
    }
    SetRow {   // Qt отсюда не обновляется: под него на Mac собираются движок браузера и оболочка
        visible: page.u.qtNew !== ""
        chevron: false
        title: "Qt"
        value: page.u.qtNew + Lang.t(" · сборка на mac", " · build on mac")
        lit: true
    }
    Item { width: 1; height: 12 }
    SetButton {
        width: parent.width
        enabled: !page.busy
        accent: !page.busy && (page.reboot || page.has)
        text: page.u.state === "checking" ? Lang.t("Проверяется…", "Checking…") : page.installing ? Lang.t("Идёт работа…", "Working…")
            : page.armed === "reboot" || page.armed === "install" ? Lang.t("Нажми ещё раз", "Tap again")
            : page.reboot ? Lang.t("Перезагрузить", "Reboot") : page.has ? Lang.t("Установить", "Install") : Lang.t("Проверить", "Check")
        onClicked: {
            if (page.reboot) page.confirm("reboot", () => naomiPhone.system.call("Reboot"))
            else if (page.has) page.confirm("install", () => page.u.call("Install"))
            else page.u.call("Check")
        }
    }
    Item { width: 1; height: 2 }
    SetRow {
        line: false
        chevron: false
        enabled: page.u.rollbackAt > 0 && !page.busy
        opacity: enabled ? 1 : 0.45
        warn: enabled
        title: page.armed === "rollback" ? Lang.t("Нажми ещё раз", "Tap again") : Lang.t("Вернуть как было", "Roll back")
        value: page.u.rollbackAt > 0 ? Lang.t("до ", "to ") + page.day(page.u.rollbackAt) : Lang.t("копии нет", "no backup")
        onOpened: page.confirm("rollback", () => page.u.call("Rollback"))
    }
}
