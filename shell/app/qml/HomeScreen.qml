// Главный экран — ряд из четырёх круглых кнопок программ внизу (пятая и дальше — вторым рядом над ним) (макет №5 «Ряд кругов», выбор владельца 7 декабря
// 2026; до того — список строк по образцу приложения Tesla). Сверху — часы и погода (WeatherPanel; 7 декабря 2026, выбор владельца из макетов). Касание кнопки открывает программу; когда палец отпущен, кнопка тускнеет
// вместе с началом перехода (TapFlash; просьба владельца 2 декабря 2026), при нажатии — ничего.
// Проект студии NaomiPhone загружен (screen — его главный экран, ShellView) — вместо списка его слои (Naomi.Screens):
// строка программы проекта открывает программу телефона с тем же именем (apps[row].id: chat, notes, settings),
// слой со ссылкой — экран проекта (openScreen → ShellView: ProjectPage).
// Обои проекта на главном рисует ShellView под ним (стоят на месте, пока над главным открывается программа) — тогда
// glass прозрачный.
import QtQuick
import Naomi.Ui
import Naomi.Screens

Item {
    id: root
    signal open(string app)
    signal openScreen(string id)        // ссылка слоя проекта на его экран
    property var screen: null            // главный экран проекта студии (null — свой список)
    property var projectApps: []         // программы проекта: [{id, title, sub, icon, to}]
    property date now: new Date()
    property color glass: Theme.canvas   // фон (прозрачный — под ним обои проекта)
    property real shiftX: 0              // сдвиг слоёв против выгорания (AOD — это главный, притушенный: AodScreen)
    property real shiftY: 0
    property real backdrop: 1            // панель «Background» (вторая ступень AOD — без неё)

    readonly property var apps: [
        { app: "camera",   title: Lang.t("Камера", "Camera"),      sub: "",            icon: "photo_camera" },
        { app: "gallery",  title: Lang.t("Галерея", "Gallery"),    sub: "",            icon: "photo_library" },
        { app: "web",      title: Lang.t("Браузер", "Browser"),    sub: "",            icon: "language" },
        { app: "settings", title: Lang.t("Настройки", "Settings"), sub: "",            icon: "settings" },
    ]

    // палец лежит на кнопке программы — оболочка заранее готовит слои перехода открытия (ShellView, openPrep)
    property int pressed: 0
    // центр кнопки программы на экране — из неё программа раскрывается; null — такой кнопки нет (экран проекта)
    function iconCenter(app) {
        const i = apps.findIndex(a => a.app === app)
        if (i < 0 || screen !== null) return null
        return Qt.point(Theme.margin + (i % 4) * (dock.d + dock.gap) + dock.d / 2 + shiftX,
                        dock.y + dock.height - dock.rowH - Math.floor(i / 4) * (dock.rowH + dock.rowGap) + dock.d / 2 + shiftY)
    }

    Rectangle { anchors.fill: parent; color: root.glass }

    ScreenView {
        visible: root.screen !== null
        scr: root.screen
        apps: root.projectApps
        device: ({ w: root.width, h: root.height, radius: 0, cutout: null })
        bezel: "transparent"
        glass: "transparent"
        shiftX: root.shiftX; shiftY: root.shiftY
        backdrop: root.backdrop
        now: root.now
        live: true
        onOpen: (to, row) => {
            const a = row >= 0 ? root.projectApps[row] : null
            if (a && a.id) root.open(a.id)
            else if (row < 0 && to) root.openScreen(to)
        }
    }

    // время, погода и шесть часов вперёд — под полосой камеры (дата и место — в самой полосе, StatusBar)
    WeatherPanel {
        visible: root.screen === null
        now: root.now
        transform: Translate { x: root.shiftX; y: root.shiftY }
    }

    // кнопки программ — ряд из четырёх кругов внизу: значок точками (DotIcon), подпись капсом шрифтом погоды под
    // кругом. Макет №5 «Ряд кругов» (shots/home-dock-variants; выбор владельца 7 декабря 2026). Поля слева и справа —
    // Theme.margin, как у погоды над ними; круги — без размытия под собой (тёмная заливка): размытие стоило бы кадров.
    Item {
        id: dock
        visible: root.screen === null
        // по четыре в ряд: первые четыре — нижний ряд, следующие — ряд над ним, слева направо
        readonly property real d: 70
        readonly property real gap: (width - 2 * Theme.margin - 4 * d) / 3
        readonly property real rowH: d + 12 + 14         // круг и подпись
        readonly property real rowGap: 22
        readonly property int rows: Math.ceil(root.apps.length / 4)
        anchors.left: parent.left; anchors.right: parent.right
        anchors.bottom: parent.bottom; anchors.bottomMargin: 36
        height: rows * rowH + (rows - 1) * rowGap
        transform: Translate { x: root.shiftX; y: root.shiftY }
        Repeater {
            model: root.apps
            Item {
                id: btn
                required property var modelData
                required property int index
                x: Theme.margin + (index % 4) * (dock.d + dock.gap)
                y: dock.height - dock.rowH - Math.floor(index / 4) * (dock.rowH + dock.rowGap)
                width: dock.d; height: dock.rowH
                opacity: 1 - 0.45 * flash.level
                TapFlash { id: flash }
                Rectangle {
                    width: dock.d; height: dock.d; radius: dock.d / 2
                    color: Qt.rgba(0.055, 0.055, 0.055, 0.62 + 0.25 * flash.level)
                    border.width: 1; border.color: "#2e2e2e"
                    DotIcon { anchors.centerIn: parent; name: btn.modelData.app }
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: dock.d + 12
                    text: btn.modelData.title.toUpperCase()
                    font.family: Theme.term; font.pixelSize: 10; font.letterSpacing: 1
                    color: Theme.muted
                }
                TapHandler {
                    onPressedChanged: root.pressed += pressed ? 1 : -1
                    onTapped: { flash.go(); root.open(btn.modelData.app) }
                }
            }
        }
    }
}
