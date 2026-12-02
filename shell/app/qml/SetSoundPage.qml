// «Настройки» → Звук: громкость, «без звука», куда идёт звук.
import QtQuick
import Naomi.Ui

SetPage {
    id: page
    readonly property var audio: naomiPhone.audio
    title: Lang.t("Звук", "Sound")
    note: (audio.muted ? Lang.t("без звука", "muted") : audio.volume + "%") + " · " + Theme.outputLabel(audio.output)

    SetFat {
        icon: page.audio.muted ? "volume_off" : "volume_up"
        label: Lang.t("Громкость", "Volume")
        note: page.audio.volume + "%"
        value: page.audio.volume / 100
        onMoved: (v) => page.audio.call("SetVolume", [v * 100])
    }
    Item { width: 1; height: 10 }
    SetSwitchRow {
        title: Lang.t("Без звука", "Mute")
        on: page.audio.muted
        onToggled: page.audio.call("SetMuted", [!page.audio.muted])
    }
    SetInfo { key: Lang.t("Выход", "Output"); value: Theme.outputLabel(page.audio.output) }
}
