// «Настройки» → Батарея (макет 01 «Глиф», docs/mockups/battery-mockups.html; правила — docs/BATTERY.md).
// Сверху — рисунок: полоса Glyph как шкала заряда с коридором режима, ток и тепло. Снизу — режим заряда, «до 100 %
// один раз» и переходы «Защита» и «Здоровье». Заряд ведёт служба naomid (объект Charge): страница только просит.
// Замер тока и тепла — naomiSystem (sys), его раз в 5 с просит SettingsPage, пока страница на экране.
// ch.available — у ядра есть рычаг заряда (правка qcom_battmgr); без него режимы тусклые и не нажимаются.
import QtQuick
import Naomi.Ui

SetPage {
    id: page
    property var sys
    signal protectRequested()
    signal healthRequested()
    signal limitsRequested()

    readonly property var b: sys.battery
    readonly property var ch: naomiPhone.charge
    readonly property int level: b.present ? b.percent : naomiPhone.battery.percent
    readonly property var modeIds: ["daily", "dock", "custom", "off"]
    readonly property var modeNames: ({ daily: Lang.t("каждый день", "daily"), dock: Lang.t("на кабеле", "docked"), custom: Lang.t("своё", "custom"), off: Lang.t("без предела", "no limit") })
    readonly property bool limited: ch.available && ch.stop < 100
    readonly property string bandText: ch.stop >= 100 ? Lang.t("до 100 %", "to 100%") : ch.start + "–" + ch.stop + Lang.t(" %", "%")
    function num(v, digits) { return Lang.num(v, digits) }
    function cycles(n) { return n + " " + Lang.n(n, "цикл", "цикла", "циклов", "cycle", "cycles") }

    // что сейчас — одной фразой
    readonly property string word: {
        if (!b.present) return Lang.t("нет данных", "no data")
        if (!ch.available)
            return ({ charging: Lang.t("заряжается", "charging"), discharging: Lang.t("разряд", "discharging"), full: Lang.t("заряжена", "full"), idle: Lang.t("не заряжается", "not charging") })[b.status] ?? ""
        switch (ch.state) {
        case "charging": return Lang.t("заряжается до ", "charging to ") + ch.stop + Lang.t(" %", "%")
        case "holding": return Lang.t("держит ", "holding ") + level + Lang.t(" %", "%")
        case "draining": return Lang.t("спускается к ", "draining to ") + ch.stop + Lang.t(" %", "%")
        case "short": return Lang.t("кабель не тянет", "cable is too weak")
        case "hot": return Lang.t("пауза: жарко, ждёт 37°", "paused: hot, waiting for 37°")
        case "full": return Lang.t("до 100 % один раз", "to 100% once")
        case "calibrating": return Lang.t("калибровка: до 100 %", "calibration: to 100%")
        default: return Lang.t("разряд", "discharging")
        }
    }
    readonly property bool onCable: ch.available ? ch.state !== "battery" : b.status === "charging" || b.status === "full"
    title: b.present ? level + "%" : Lang.t("Батарея", "Battery")
    note: b.present ? Lang.t("батарея · ", "battery · ") + word : Lang.t("нет данных", "no data")
    noteColor: ch.available && ch.state === "hot" ? Theme.bad : onCable ? Theme.amber : Theme.muted

    // здоровье — для строки внизу; спрашиваем, когда страницу открыли
    property var health: ({})
    onVisibleChanged: if (visible) ch.call("Health", [], h => page.health = h)
    readonly property string protectWord: {
        const on = []
        if (ch.heat) on.push(Lang.t("жара", "heat"))
        if (ch.longPlug) on.push(Lang.t("3 дня", "3 days"))
        if (ch.calibrate) on.push(Lang.t("калибровка", "calibration"))
        return on.length ? on.join(" · ") : Lang.t("выкл", "off")
    }

    SetHeroGlyph {
        x: -Theme.pageMargin
        width: page.width
        level: page.level
        up: page.ch.stop
        lo: page.ch.start
        band: page.limited
        hot: page.ch.available && page.ch.state === "hot"
        bandValue: page.bandText
        bandLabel: Lang.t("коридор · ", "range · ") + (page.ch.longPlugActive ? Lang.t("долго на кабеле", "long on cable") : page.modeNames[page.ch.mode] ?? "")
        currentValue: !page.b.present ? "…" : (page.b.currentMa > 0 ? "+" : page.b.currentMa < 0 ? "−" : "")
                                              + Math.abs(page.b.currentMa) + Lang.t(" мА", " mA")
        currentLabel: !page.b.present ? Lang.t("ток", "current") : page.b.currentMa > 30 ? Lang.t("ток · заряд", "current · charging")
                    : page.b.currentMa < -30 ? Lang.t("ток · разряд", "current · discharging") : Lang.t("батарея отдыхает", "battery resting")
        tempValue: page.b.present ? page.num(page.b.tempC, 1) + "°" : "…"
    }
    SetChoice {
        title: Lang.t("Режим · ", "Mode · ") + (page.modeNames[page.ch.mode] ?? "")
        note: page.ch.available ? page.bandText + (page.ch.mode === "custom" ? "  ›" : "") : Lang.t("нужна правка ядра", "kernel patch needed")
        noteColor: page.ch.available ? Theme.amber : Theme.dim
        faded: !page.ch.available
        options: Lang.en ? ["daily", "dock", "custom", "100%"] : ["день", "кабель", "своё", "100 %"]
        current: page.modeIds.indexOf(page.ch.mode)
        onPicked: (i) => {
            if (!page.ch.available) return
            page.ch.call("SetMode", [page.modeIds[i]])
            if (page.modeIds[i] === "custom") page.limitsRequested()
        }
        onNoteTapped: if (page.ch.available && page.ch.mode === "custom") page.limitsRequested()
    }
    Item { width: 1; height: 2 }
    SetButton {
        width: parent.width
        enabled: page.ch.available && (page.limited || page.ch.fullOnce)
        accent: page.ch.fullOnce
        text: page.ch.fullOnce ? Lang.t("Отменить «до 100 %»", "Cancel “to 100%”") : Lang.t("До 100 % один раз", "To 100% once")
        onClicked: page.ch.call("ChargeFull", [!page.ch.fullOnce])
    }
    Item { width: 1; height: 12 }
    SetRow {
        title: Lang.t("Защита", "Protection")
        value: page.protectWord
        lit: page.ch.available && (page.ch.heat || page.ch.longPlug || page.ch.calibrate)
        onOpened: page.protectRequested()
    }
    SetRow {
        title: Lang.t("Здоровье", "Health")
        value: (page.health.soh > 0 ? page.health.soh + Lang.t(" % · ", "% · ") : "") + (page.b.present ? page.cycles(page.b.cycles) : "")
        onOpened: page.healthRequested()
    }
}
