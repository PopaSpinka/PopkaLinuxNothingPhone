// «Настройки» → Батарея → Здоровье: что батарея говорит о себе сама (naomid, Charge.Health()). Только справка.
// Ёмкости в мА·ч сейчас нет: драйвер qcom_battmgr её не отдаёт (docs/BATTERY.md).
import QtQuick
import Naomi.Ui

SetPage {
    id: page
    property var h: ({})
    function day(t) { return Lang.day(t) }
    function num(v, digits) { return Lang.num(v, digits) }
    onVisibleChanged: if (visible) naomiPhone.charge.call("Health", [], r => page.h = r)
    title: h.soh > 0 ? h.soh + "%" : Lang.t("Здоровье", "Health")
    note: h.soh > 0 ? Lang.t("здоровье батареи", "battery health") + (h.soh >= 95 ? Lang.t(" · как новая", " · like new") : "") : Lang.t("батарея", "battery")

    SetInfo { key: Lang.t("Циклов", "Cycles"); value: page.h.cycles !== undefined ? "" + page.h.cycles : "…" }
    SetInfo { key: Lang.t("Сопротивление", "Resistance"); value: page.h.resistanceMohm > 0 ? page.h.resistanceMohm + Lang.t(" мОм", " mΩ") : "…" }
    SetInfo { key: Lang.t("Полный заряд", "Full charge"); value: page.h.voltageMaxMv > 0 ? page.num(page.h.voltageMaxMv / 1000, 2) + Lang.t(" В", " V") : "…" }
    SetInfo { key: Lang.t("По паспорту", "Design capacity"); value: page.h.designMah > 0 ? page.h.designMah + Lang.t(" мА·ч", " mAh") : "…" }
    SetInfo { key: Lang.t("Последний раз 100 %", "Last at 100%"); value: page.h.lastFull > 0 ? page.day(page.h.lastFull) : Lang.t("не видела", "not seen") }
    SetInfo { key: Lang.t("Калибровка", "Calibration"); value: page.h.nextCalibration > 0 ? page.day(page.h.nextCalibration) : Lang.t("выключена", "off") }
}
