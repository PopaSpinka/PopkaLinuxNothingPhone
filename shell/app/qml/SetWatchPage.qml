// «Настройки» → Часы: часы PopkaWatch (docs/WATCH.md) — то же, что приложение для iPhone. Сверху — заряд часов
// (SetHeroWatch), снизу — связь и кнопки: «Найти часы» и привязка, «Отвязать». Данные и действия — служба
// naomi-watchd (naomiPhone.watch): она ждёт визитов часов и сама отвечает им временем и погодой, страница только
// показывает. Часы — у одного телефона за раз: перейти с iPhone — на часах Phone → Unpair, потом Pair.
import QtQuick
import Naomi.Ui

SetPage {
    id: page
    readonly property var w: naomiPhone.watch
    readonly property bool paired: w.address !== ""
    property real nowS: Date.now() / 1000
    property bool confirmForget: false
    onVisibleChanged: { nowS = Date.now() / 1000; confirmForget = false; if (!visible && w.state === "searching") w.call("StopSearch") }
    Connections { target: page.w; function onLastSeenChanged() { page.nowS = Date.now() / 1000 } }
    Timer {   // «N мин назад» — раз в минуту, пока страница на экране
        interval: 60000
        repeat: true
        running: page.visible && naomiPower.displayOn
        onTriggered: page.nowS = Date.now() / 1000
    }

    function dur(sec) {
        const m = Math.max(0, Math.round(sec / 60)), h = Math.floor(m / 60)
        if (h >= 48) return Math.round(h / 24) + Lang.t(" дн.", " days")
        if (h > 0) return h + Lang.t(" ч ", " h ") + (m % 60) + Lang.t(" мин", " min")
        return m + Lang.t(" мин", " min")
    }
    function ago(t) {
        const s = nowS - t
        if (s < 60) return Lang.t("только что", "just now")
        return dur(s) + Lang.t(" назад", " ago")
    }

    // заряд, как его считает приложение для iPhone: на батарее — с какого времени и сколько осталось
    readonly property bool onBattery: w.since > 0 && w.plugged === 0 && !w.usb
    readonly property real leftH: onBattery && w.rate > 0 && w.percent >= 0
                                  ? Math.max(0, w.percent / w.rate - (nowS - w.lastSeen) / 3600) : -1
    readonly property string stateLine: {
        switch (w.state) {
        case "off": return Lang.t("Bluetooth выключен", "Bluetooth is off")
        case "searching": return Lang.t("ищу часы рядом…", "looking for a watch…")
        case "pairing": return Lang.t("привязываюсь…", "pairing…")
        case "exchanging": return Lang.t("● на связи · сейчас", "● connected · now")
        case "waiting": return w.lastSeen > 0 ? (nowS - w.lastSeen < 3600 + 600 ? "● " : "") + Lang.t("на связи · ", "seen · ") + ago(w.lastSeen)
                                              : Lang.t("ждёт визита часов", "waiting for the watch")
        default: return Lang.t("часы не привязаны", "no watch paired")
        }
    }
    readonly property string noteText: {
        switch (w.note) {
        case "unpaired": return Lang.t("Часы отвязали на самих часах. Чтобы привязать снова: на часах Phone → Pair, здесь — «Найти часы».",
                                       "The watch was unpaired on the watch. To pair again: on the watch Phone → Pair, here — Find a watch.")
        case "others": return Lang.t("Часы привязаны к другому телефону. На часах: Phone → Unpair, потом Pair — и снова «Найти часы».",
                                     "The watch is paired with another phone. On the watch: Phone → Unpair, then Pair — and Find a watch again.")
        case "failed": return Lang.t("Не вышло. Разбудите часы тапом и попробуйте ещё раз.", "It didn’t work. Wake the watch with a tap and try again.")
        }
        return ""
    }

    title: paired ? w.name || "PopkaWatch" : Lang.t("Часы", "Watch")
    note: stateLine
    noteColor: w.state === "exchanging" || (w.state === "waiting" && w.lastSeen > 0 && nowS - w.lastSeen < 4200) ? Theme.amber : Theme.muted

    SetHeroWatch {
        visible: page.paired
        x: -Theme.pageMargin
        width: page.width
        round: page.w.board === "" ? true : page.w.round
        percent: page.w.percent
        charging: page.w.charging || page.w.usb
        log: page.w.log
        nowS: page.nowS
        leftValue: page.onBattery ? page.dur(page.nowS - page.w.since)
                 : page.w.since > 0 && page.w.plugged > page.w.since ? page.dur(page.w.plugged - page.w.since) : ""
        leftLabel: page.onBattery ? Lang.t("на батарее", "on battery") : Lang.t("прошлый забег", "last run")
        rightValue: page.onBattery ? (page.leftH >= 0 ? "≈ " + page.dur(page.leftH * 3600) : "…")
                  : page.w.rate > 0 ? page.dur(100 / page.w.rate * 3600) : ""
        rightLabel: page.onBattery ? Lang.t("осталось", "left") : Lang.t("полный заряд", "full lasts")
    }

    // ---- часы привязаны ----
    SetInfo {
        visible: page.paired
        key: Lang.t("Заряд", "Battery")
        value: page.w.millivolts <= 0 ? (page.w.usb ? Lang.t("на кабеле, без батареи", "on cable, no battery") : "…")
             : (page.w.charging ? Lang.t("заряжается · ", "charging · ") : page.w.usb ? Lang.t("на кабеле · ", "on cable · ") : "")
                                       + Lang.num(page.w.millivolts / 1000, 2) + Lang.t(" В", " V")
    }
    SetInfo {
        visible: page.paired
        key: Lang.t("Расход", "Drain")
        value: page.w.rate > 0 ? Lang.num(page.w.rate, 1) + Lang.t(" %/ч", "%/h")
             : page.w.millivolts <= 0 ? "—" : Lang.t("считаю", "measuring")
    }
    SetInfo {
        visible: page.paired
        key: Lang.t("Последний обмен", "Last exchange")
        value: page.w.lastSeen > 0 ? page.ago(page.w.lastSeen) + (page.w.exchange > 0 ? " · " + Lang.num(page.w.exchange, 1) + Lang.t(" с", " s") : "")
                                   : Lang.t("ещё не было", "none yet")
    }
    SetInfo {
        visible: page.paired && page.w.firmware !== ""
        key: Lang.t("Прошивка", "Firmware")
        value: page.w.firmware
    }
    Item { visible: page.paired; width: 1; height: 14 }
    SetButton {
        visible: page.paired
        width: parent.width
        text: page.confirmForget ? Lang.t("Нажмите ещё раз — отвязать", "Tap again to unpair") : Lang.t("Отвязать часы", "Unpair the watch")
        accent: page.confirmForget
        onClicked: {
            if (!page.confirmForget) { page.confirmForget = true; return }
            page.confirmForget = false
            page.w.call("Forget")
        }
    }
    Text {
        visible: page.paired
        width: parent.width
        topPadding: 10
        wrapMode: Text.WordWrap
        text: Lang.t("Отвязать здесь — телефон забудет часы. Чтобы часы перестали звать телефон, на часах: Phone → Unpair.",
                     "Unpairing here makes the phone forget the watch. To stop the watch calling this phone: on the watch Phone → Unpair.")
        font.family: Theme.soft
        font.variableAxes: Theme.softAxes
        font.pixelSize: 14
        color: Theme.dim
    }

    // ---- часов нет: найти и привязать ----
    Text {
        visible: !page.paired
        width: parent.width
        bottomPadding: 14
        wrapMode: Text.WordWrap
        text: page.noteText !== "" ? page.noteText
              : Lang.t("1. На часах откройте Phone и нажмите Pair.\n2. Здесь — «Найти часы», потом коснитесь своих.",
                       "1. On the watch open Phone and tap Pair.\n2. Here — Find a watch, then tap yours.")
        font.family: Theme.soft
        font.variableAxes: Theme.softAxes
        font.pixelSize: 16
        lineHeight: 1.15
        color: page.noteText !== "" ? Theme.bad : Theme.muted
    }
    Repeater {
        model: page.paired ? [] : page.w.nearby
        delegate: SetRow {
            required property var modelData
            icon: "watch"
            title: modelData.name
            value: modelData.rssi > -60 ? Lang.t("рядом", "close") : modelData.rssi > -80 ? Lang.t("недалеко", "near") : Lang.t("далеко", "far")
            lit: true
            onOpened: page.w.call("Pair", [modelData.address])
        }
    }
    Item { visible: !page.paired; width: 1; height: 14 }
    SetButton {
        visible: !page.paired
        width: parent.width
        enabled: page.w.state !== "off" && page.w.state !== "pairing"
        accent: page.w.state !== "searching"
        text: page.w.state === "searching" ? Lang.t("Остановить поиск", "Stop searching")
            : page.w.state === "pairing" ? Lang.t("Привязываюсь…", "Pairing…") : Lang.t("Найти часы", "Find a watch")
        onClicked: page.w.call(page.w.state === "searching" ? "StopSearch" : "Search")
    }
}
