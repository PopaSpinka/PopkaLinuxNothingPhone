// «Настройки» → Батарея → Своё: свой коридор заряда. «Заряжать до» — 50…100 %, «снова с» — от 20 % и не ближе
// 5 % к верху (границы проверяет и служба: Charge.SetLimits). Шаг — 5 %. Ползунки — как яркость.
import QtQuick
import Naomi.Ui

SetPage {
    id: page
    readonly property var ch: naomiPhone.charge
    function step(v, from, to) { return Math.round((from + v * (to - from)) / 5) * 5 }
    function send(up, lo) {
        lo = Math.max(20, Math.min(lo, up - 5))
        if (up !== ch.upper || lo !== ch.lower) ch.call("SetLimits", [up, lo])
    }
    title: Lang.t("Своё", "Custom")
    note: ch.upper >= 100 ? Lang.t("до 100 %, снова с ", "to 100%, again from ") + ch.lower + Lang.t(" %", "%") : ch.lower + "–" + ch.upper + Lang.t(" %", "%")
    noteColor: Theme.amber

    SetFat {
        icon: "arrow_upward"
        label: Lang.t("Заряжать до", "Charge to")
        note: page.ch.upper + Lang.t(" %", "%")
        value: (page.ch.upper - 50) / 50
        onMoved: (v) => page.send(page.step(v, 50, 100), page.ch.lower)
    }
    Item { width: 1; height: 10 }
    SetFat {
        icon: "arrow_downward"
        label: Lang.t("Снова с", "Resume at")
        note: page.ch.lower + Lang.t(" %", "%")
        value: (page.ch.lower - 20) / 75
        onMoved: (v) => page.send(page.ch.upper, page.step(v, 20, 95))
    }
    Item { width: 1; height: 10 }
    SetInfo {
        key: Lang.t("Для батареи", "For the battery")
        value: page.ch.upper <= 60 ? Lang.t("лучше всего", "best") : page.ch.upper <= 80 ? Lang.t("бережно", "gentle") : page.ch.upper < 100 ? Lang.t("терпимо", "acceptable") : Lang.t("без защиты", "no protection")
    }
}
