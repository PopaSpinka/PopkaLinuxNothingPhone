// «Настройки» → О телефоне: модель, чип, экран, система и ядро, оболочка. Данные — замер naomiSystem (sys).
import QtQuick
import Naomi.Ui

SetPage {
    id: page
    property var sys
    title: Lang.t("О телефоне", "About phone")
    note: sys.model || ""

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
}
