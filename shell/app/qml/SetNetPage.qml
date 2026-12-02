// «Настройки» → Сеть: Wi-Fi и Bluetooth (выключатель и переход к своему экрану), модем сотовой связи.
import QtQuick
import Naomi.Ui

SetPage {
    id: page
    signal wifiRequested()
    signal bluetoothRequested()
    readonly property var wifi: naomiPhone.wifi
    readonly property var bt: naomiPhone.bluetooth
    readonly property var cell: naomiPhone.cell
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
}
