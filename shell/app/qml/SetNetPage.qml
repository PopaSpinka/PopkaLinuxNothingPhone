// «Настройки» → Сеть: Wi-Fi и Bluetooth (выключатель и переход к своему экрану), модем сотовой связи, интернет по
// кабелю через Малинку (docs/DESKTOP.md, «Интернет по кабелю»).
import QtQuick
import Naomi.Ui

SetPage {
    id: page
    signal wifiRequested()
    signal bluetoothRequested()
    readonly property var wifi: naomiPhone.wifi
    readonly property var bt: naomiPhone.bluetooth
    readonly property var cell: naomiPhone.cell
    readonly property var cable: naomiPhone.cable
    readonly property var btDev: bt.devices.find(d => d.connected)
    readonly property bool inNet: cell.state === "registered" || cell.state === "roaming"
    title: Lang.t("Сеть", "Network")
    note: wifi.state === "connected" ? wifi.ssid : "wi-fi: " + Theme.wifiLabel(wifi)

    SetSwitchRow {
        title: "Wi-Fi"
        nav: true
        sub: page.wifi.state === "connected" ? page.wifi.ssid : Theme.wifiLabel(page.wifi)
        on: page.wifi.enabled
        onToggled: page.wifi.call("SetEnabled", [!page.wifi.enabled])
        onOpened: page.wifiRequested()
    }
    SetSwitchRow {
        title: "Bluetooth"
        nav: true
        sub: !page.bt.powered ? Lang.t("выключен", "off") : page.btDev ? page.btDev.name : Lang.t("включён", "on")
        on: page.bt.powered
        onToggled: page.bt.call("SetPowered", [!page.bt.powered])
        onOpened: page.bluetoothRequested()
    }
    SetSwitchRow {   // выключен — не ищет сеть и не мешает Wi-Fi
        title: Lang.t("Модем", "Modem")
        sub: !page.cell.enabled ? Lang.t("выключен", "off") : page.inNet ? (page.cell.operator || Lang.t("в сети", "online")) : Theme.cellLabel(page.cell.state)
        on: page.cell.enabled
        onToggled: page.cell.call("SetEnabled", [!page.cell.enabled])
    }
    SetSwitchRow {   // включён — на кабеле у Малинки интернет идёт по кабелю, если он у неё есть; выключен — всегда Wi-Fi
        title: Lang.t("Интернет по кабелю", "Internet over cable")
        sub: {
            switch (page.cable.state) {
            case "off": return Lang.t("выключен: всегда Wi-Fi", "off: always Wi-Fi")
            case "checking": return Lang.t("проверяю кабель…", "checking the cable…")
            case "cable": return Lang.t("сейчас по кабелю", "on the cable now")
            case "none": return Lang.t("через кабель интернета нет: Wi-Fi", "no internet on the cable: Wi-Fi")
            default: return Lang.t("у Малинки, если у неё есть интернет", "at the Pi, when it has internet")
            }
        }
        on: page.cable.enabled
        onToggled: page.cable.call("SetEnabled", [!page.cable.enabled])
    }
}
