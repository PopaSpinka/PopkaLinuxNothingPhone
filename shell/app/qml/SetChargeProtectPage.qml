// «Настройки» → Батарея → Защита: что служба naomid делает сама, чтобы батарея жила дольше (docs/BATTERY.md).
// Подпись янтарная, когда защита включена. Экран второго уровня: назад — жест от левого края.
import QtQuick
import Naomi.Ui

SetPage {
    id: page
    readonly property var ch: naomiPhone.charge
    function day(t) { return Lang.day(t) }
    readonly property int count: (ch.heat ? 1 : 0) + (ch.longPlug ? 1 : 0) + (ch.calibrate ? 1 : 0) + (ch.slow ? 1 : 0)
                                 + (ch.lowOff ? 1 : 0)
    title: Lang.t("Защита", "Protection")
    note: ch.available ? count + Lang.t(" из 5 включено", " of 5 on") : Lang.t("заряд пока не управляется: нужна правка ядра", "charging is not controlled yet: kernel patch needed")

    SetSwitchRow {   // 40 °C — заряд на паузу до 37 °C; полчаса теплее 35 °C на кабеле — верх не выше 60 %
        title: Lang.t("Жара", "Heat")
        sub: page.ch.warm ? Lang.t("тепло: сейчас не выше 60 %", "warm: capped at 60% for now") : Lang.t("пауза с 40°; выше 35° — до 60 %", "pause at 40°; above 35° — up to 60%")
        on: page.ch.heat
        onToggled: page.ch.call("SetOption", ["heat", !page.ch.heat])
    }
    SetSwitchRow {   // трое суток без отключения в режиме «каждый день» — коридор 45–55 %, пока кабель не вынут
        title: Lang.t("Долго на кабеле", "Long on cable")
        sub: page.ch.longPlugActive ? Lang.t("сейчас держит 45–55 %", "holding 45–55% now") : Lang.t("через 3 дня держать 45–55 %", "after 3 days hold 45–55%")
        on: page.ch.longPlug
        onToggled: page.ch.call("SetOption", ["longplug", !page.ch.longPlug])
    }
    SetSwitchRow {   // раз в 30 дней один заряд до 100 % и полчаса на нём: чтобы проценты не врали
        title: Lang.t("Калибровка", "Calibration")
        sub: Lang.t("раз в 30 дней до 100 %", "to 100% every 30 days") + (page.ch.calibrate && page.ch.nextCalibration > 0
                                           ? " · " + page.day(page.ch.nextCalibration) : "")
        on: page.ch.calibrate
        onToggled: page.ch.call("SetOption", ["calibrate", !page.ch.calibrate])
    }
    SetSwitchRow {   // предел тока заряда 1,5 А вместо того, что даст зарядка (до 6,5 А): дольше, но прохладнее
        title: Lang.t("Медленная зарядка", "Slow charging")
        sub: Lang.t("не быстрее 1,5 А: меньше тепла", "1.5 A at most: less heat")
        on: page.ch.slow
        onToggled: page.ch.call("SetOption", ["slow", !page.ch.slow])
    }
    SetSwitchRow {
        title: Lang.t("Выключать на 3 %", "Power off at 3%")
        sub: Lang.t("без кабеля: чтобы не лежал пустым", "off the cable: so it never sits empty")
        on: page.ch.lowOff
        onToggled: page.ch.call("SetOption", ["lowoff", !page.ch.lowOff])
    }
}
