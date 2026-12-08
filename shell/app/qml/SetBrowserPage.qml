// «Настройки» → «Система» → Браузер: блокировка рекламы и слежки (naomiWeb — shell/app/web_settings.h, docs/WEB.md).
// Выключатель действует на открытый браузер сразу, но уже загруженную страницу надо обновить.
import QtQuick
import Naomi.Ui

SetPage {
    id: page
    readonly property bool loading: naomiWeb.state === "loading"
    readonly property string listText: naomiWeb.rules > 0
                                       ? naomiWeb.rules + " " + Lang.n(naomiWeb.rules, "адрес", "адреса", "адресов", "address", "addresses")
                                       : loading ? Lang.t("скачивается…", "downloading…") : Lang.t("не скачан", "not downloaded")
    title: Lang.t("Браузер", "Browser")
    note: naomiWeb.shield ? Lang.t("реклама и слежка блокируются", "ads and trackers are blocked")
                          : Lang.t("реклама не блокируется", "ads are not blocked")

    Text {
        width: parent.width
        wrapMode: Text.WordWrap
        text: Lang.t("Браузер не загружает рекламу и счётчики, которые следят за вами: страницы открываются быстрее и листаются плавнее. Если сайт перестал работать или просит отключить блокировку — выключите её здесь и обновите страницу.",
                     "The browser skips ads and trackers that follow you around: pages load faster and scroll smoother. If a site stops working or asks you to turn the blocker off, switch it off here and reload the page.")
        font.family: Theme.soft
        font.variableAxes: Theme.softAxes
        font.pixelSize: 15
        lineHeight: 1.25
        color: Theme.muted
    }
    Item { width: 1; height: 18 }
    SetSwitchRow {
        title: Lang.t("Блокировка рекламы", "Block ads")
        sub: Lang.t("и слежки", "and trackers")
        on: naomiWeb.shield
        onToggled: naomiWeb.shield = !naomiWeb.shield
    }
    SetInfo { key: Lang.t("Список", "List"); value: page.listText }
    SetInfo {
        visible: naomiWeb.rules > 0
        key: Lang.t("Обновлён", "Updated")
        value: naomiWeb.rules > 0 ? Lang.date(naomiWeb.updated) : ""
    }
    Text {
        visible: naomiWeb.state === "error"
        width: parent.width
        wrapMode: Text.WordWrap
        topPadding: 10
        text: Lang.t("Список скачать не удалось: проверьте сеть и попробуйте ещё раз.",
                     "Could not download the list: check the network and try again.")
        font.family: Theme.soft
        font.variableAxes: Theme.softAxes
        font.pixelSize: 15
        color: Theme.amber
    }
    Item { width: 1; height: 18 }
    SetButton {
        width: parent.width
        enabled: !page.loading
        text: page.loading ? Lang.t("Скачивается…", "Downloading…")
              : naomiWeb.rules > 0 ? Lang.t("Обновить список", "Update the list") : Lang.t("Скачать список", "Download the list")
        onClicked: naomiWeb.refresh()
    }
}
