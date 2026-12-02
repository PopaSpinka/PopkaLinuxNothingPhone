// «Настройки» → Экраны (docs/SCREENS.md): на какие экраны выведен рабочий стол и какой из них главный. Вид выбран
// пользователем из десяти макетов — Т10 «Три положения» (21 ноября 2026): сверху выключатель стола (он же плитка
// «трансляция»), ниже у каждого экрана один переключатель — заставка, стол, главный. Главный — один: форма стола —
// его, остальные показывают ту же картинку с полями. Экраны — все, что телефон видел (naomiStream.screens): монитор
// приставки, окно Mac, планшет; не на связи — тускло, выбор для него можно поставить заранее, «убрать» — забыть.
// Вид — как у остальных разделов новых «Настроек» (1 декабря 2026): SetPage, выключатель и полосы выбора внизу.
import QtQuick
import Naomi.Ui

SetPage {
    id: root
    property bool active                // страница на экране
    property bool inUse                 // раздел открыт или открывается / закрывается (строки списка держатся)

    readonly property var screens: naomiStream.screens
    readonly property int showing: screens.filter(s => s.state === "desk").length
    readonly property var mainNow: screens.find(s => s.mainNow && s.state !== "offline")
    readonly property string deskValue: !naomiStream.enabled ? Lang.t("выкл", "off")
                                        : showing === 1 ? Lang.t("на 1 экране", "on 1 screen") : showing > 1 ? Lang.t("на ", "on ") + showing + Lang.t(" экранах", " screens")
                                        : screens.some(s => s.on) ? Lang.t("ждёт экран", "waiting for a screen") : Lang.t("нет экранов", "no screens")

    title: Lang.t("Рабочий стол", "Desktop")
    note: !naomiStream.enabled ? Lang.t("выключен", "off")
          : root.mainNow ? Lang.t("форма стола ", "desktop shape ") + root.mainNow.aspect + Lang.t(" · главный — ", " · main — ") + root.mainNow.title : root.deskValue

    Text {
        visible: root.screens.length === 0
        width: parent.width
        wrapMode: Text.WordWrap
        bottomPadding: 16
        text: Lang.t("Экранов ещё не было. Включи приставку, окно на Mac или планшет — они появятся здесь.", "No screens yet. Turn on the set-top box, the Mac window, or a tablet — they will show up here.")
        font.family: Theme.sans
        font.pixelSize: 16
        lineHeight: 1.3
        color: Theme.muted
    }
    SetSwitchRow {
        title: Lang.t("Рабочий стол", "Desktop")
        sub: root.deskValue
        on: naomiStream.enabled
        onToggled: naomiStream.enabled = !naomiStream.enabled
    }
    Repeater {
        model: root.inUse ? root.screens : []
        delegate: SetChoice {
            id: scr
            required property var modelData
            readonly property bool offline: modelData.state === "offline"
            // не на связи, но включится сам, как только его поставят на «стол» или «главный» (телевизор)
            readonly property bool standby: modelData.state === "standby"
            title: modelData.title
            // «убрать» (забыть экран) — только у пропавшего; спящий телевизор — обычное его состояние
            note: offline ? Lang.t("нет связи · убрать", "offline · remove")
                          : standby ? [modelData.aspect, Lang.t("спит", "asleep")].filter(t => t !== "").join(" · ")
                          : [modelData.aspect, modelData.via].filter(t => t !== "").join(" · ")
            noteColor: offline ? Theme.bad : Theme.dim
            faded: offline
            options: Lang.en ? ["saver", "desktop", "main"] : ["заставка", "стол", "главный"]
            current: modelData.position
            onPicked: (i) => naomiStream.setScreenPosition(modelData.id, i)
            onNoteTapped: if (offline) naomiStream.forgetScreen(modelData.id)
        }
    }
}
