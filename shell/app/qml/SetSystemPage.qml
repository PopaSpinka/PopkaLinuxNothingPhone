// «Настройки» → Система: сведения о телефоне (модель, чип, экран, система, ядро, оболочка — раньше отдельный раздел
// «О телефоне»), нагрузка (память, процессор, частоты, видеочип, тепло), входы в «Рабочий стол» и «Браузер» (раньше —
// разделы главной; перенесены по просьбе владельца 7 декабря 2026), обновления, язык, погода (место для главного экрана), HUD разработчика, перезагрузка
// и перезагрузка в загрузчик (FASTBOOT MODE — для прошивки с Mac; просьба владельца, 2 декабря 2026).
// Обе — со второго касания: первое меняет надпись и ждёт 4 с (как раньше плитка, docs/NAOMID.md «Система»).
import QtQuick
import Naomi.Ui

SetPage {
    id: page
    property var sys
    property bool hudOn
    signal hudToggled()
    signal updateRequested()
    signal langRequested()
    signal weatherRequested()
    signal deskRequested()
    signal browserRequested()
    property string armed: ""        // какая строка ждёт второго касания: "reboot", "fastboot"
    function confirm(what, method) {
        if (armed === what) {
            armed = ""
            naomiPhone.system.call(method)
        } else {
            armed = what
            rebootTimer.restart()
        }
    }
    function num(v, digits) { return Lang.num(v, digits) }
    Timer { id: rebootTimer; interval: 4000; onTriggered: page.armed = "" }
    title: Lang.t("Система", "System")
    fromBottom: true
    note: sys.model || ""

    // о телефоне
    SetInfo { key: Lang.t("Модель", "Model"); value: page.sys.model || "…" }
    SetInfo { key: Lang.t("Чип", "Chip"); visible: page.sys.soc !== ""; value: page.sys.soc }
    SetInfo {
        key: Lang.t("Экран", "Display")
        value: page.sys.screen.width > 0 ? page.sys.screen.width + " × " + page.sys.screen.height + " · "
                                           + Math.round(page.sys.screen.hz) + Lang.t(" Гц", " Hz") : "…"
    }
    SetInfo { key: Lang.t("Система", "System"); value: page.sys.os || "…" }
    SetInfo { key: Lang.t("Ядро", "Kernel"); value: page.sys.kernel ? "Linux " + page.sys.kernel : "…" }
    SetInfo { key: Lang.t("Оболочка", "Shell"); value: "PopkaLinuxNothingPhone" }
    Item { width: 1; height: 24 }

    // нагрузка
    SetInfo {
        key: Lang.t("Память", "Memory")
        value: page.sys.memTotal > 0 ? page.num(page.sys.memUsed / 1073741824, 1) + Lang.t(" из ", " of ")
                                       + page.num(page.sys.memTotal / 1073741824, 1) + Lang.t(" ГБ", " GB") : "…"
    }
    SetInfo { key: Lang.t("Процессор", "Processor"); value: (page.sys.cpuLoad < 0 ? "…" : Math.round(page.sys.cpuLoad) + "%") + " · " + page.sys.cores + Lang.t(" ядер", " cores") }
    SetInfo {   // кластеры: малые ядра · большие · главное
        key: Lang.t("Частота", "Frequency")
        value: page.sys.freqs.length ? page.sys.freqs.map(f => page.num(f, 2)).join(" · ") + Lang.t(" ГГц", " GHz") : "…"
    }
    SetInfo { key: Lang.t("Видеочип", "GPU"); visible: page.sys.gpuMhz > 0; value: Math.round(page.sys.gpuMhz) + Lang.t(" МГц", " MHz") }
    SetInfo {
        key: Lang.t("Тепло", "Heat")
        value: (page.sys.cpuC < 0 ? "…" : Lang.t("процессор ", "cpu ") + page.num(page.sys.cpuC, 1) + "°")
               + (page.sys.skinC < 0 ? "" : Lang.t(" · корпус ", " · case ") + page.num(page.sys.skinC, 1) + "°")
    }
    Item { width: 1; height: 24 }

    // что нажимается — внизу, под пальцем
    SetRow {   // стол на внешних экранах (docs/SCREENS.md)
        title: Lang.t("Рабочий стол", "Desktop")
        readonly property int live: naomiStream.screens.filter(s => s.state === "desk").length
        value: !naomiStream.enabled ? Lang.t("выкл", "off") : live ? Lang.t("экранов: ", "screens: ") + live : Lang.t("ждёт экран", "waiting for a screen")
        lit: naomiStream.enabled && live > 0
        onOpened: page.deskRequested()
    }
    SetRow {   // блокировка рекламы (docs/WEB.md)
        title: Lang.t("Браузер", "Browser")
        value: naomiWeb.shield ? Lang.t("без рекламы", "ads blocked") : Lang.t("с рекламой", "ads shown")
        onOpened: page.browserRequested()
    }
    SetSwitchRow {
        title: "HUD"
        sub: Lang.t("счётчик кадров поверх экрана", "frame counter on top of the screen")
        on: page.hudOn
        onToggled: page.hudToggled()
    }
    SetRow {   // обновление системы без ядра (docs/UPDATE.md)
        title: Lang.t("Обновления", "Updates")
        value: naomiPhone.update.state === "reboot" ? Lang.t("нужна перезагрузка", "reboot needed")
             : naomiPhone.update.count > 0 ? Lang.t("есть: ", "available: ") + naomiPhone.update.count : Lang.t("свежая", "up to date")
        lit: naomiPhone.update.state === "reboot" || naomiPhone.update.count > 0
        onOpened: page.updateRequested()
    }
    SetRow {   // язык оболочки: русский или английский (docs/LANG.md)
        title: Lang.t("Язык", "Language")
        value: Lang.name
        onOpened: page.langRequested()
    }
    SetRow {   // место погоды на главном экране (Weather.qml)
        title: Lang.t("Погода", "Weather")
        value: Weather.hasPlace ? Weather.place.name + (Weather.place.zip !== "" ? " " + Weather.place.zip : "") : Lang.t("не задано", "not set")
        onOpened: page.weatherRequested()
    }
    SetRow {   // загрузчик: на его экране вынуть и вставить кабель — тогда Mac видит телефон (docs/INSTALL.md)
        height: 64
        chevron: false
        title: page.armed === "fastboot" ? Lang.t("Нажми ещё раз", "Tap again") : Lang.t("В режим FASTBOOT", "Reboot to FASTBOOT")
        value: page.armed === "fastboot" ? "" : Lang.t("для прошивки", "for flashing")
        onOpened: page.confirm("fastboot", "RebootBootloader")
    }
    SetRow {   // телефон целиком — службой железа
        height: 64
        chevron: false
        warn: true
        title: page.armed === "reboot" ? Lang.t("Нажми ещё раз", "Tap again") : Lang.t("Перезагрузка", "Reboot")
        onOpened: page.confirm("reboot", "Reboot")
    }
}
