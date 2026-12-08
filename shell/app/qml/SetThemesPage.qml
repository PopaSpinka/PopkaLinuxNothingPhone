// «Настройки» → Темы: вид главного экрана «Настроек» («Витрина» — телефон и список, «Кольца» — три кольца и две
// группы) и цвет акцента. Выбор помнит Theme.look (~/.config/naomi/look.ini). Миниатюры — схемы из прямоугольников,
// не живые экраны. Сверху — «Обои главного экрана»: лента исходных картинок (naomiWallpaper.pictures) и «нет»;
// касание картинки открывает подгонку (SetWallPage), рамка — у той, что стоит сейчас.
import QtQuick
import Naomi.Ui

SetPage {
    id: page
    title: Lang.t("Темы", "Themes")
    note: Lang.t("вид главного экрана настроек", "look of the settings home screen")

    component Thumb: Item {
        id: th
        property bool rings: false
        property bool sel: false
        property string name
        property string sub
        signal picked()
        width: 168; height: 268
        Rectangle {
            id: frame
            width: parent.width; height: 208
            radius: 22
            color: "#000000"
            border.width: th.sel ? 2.5 : 1.5
            border.color: th.sel ? Theme.amber : "#34322d"
            // «Витрина»: телефон и строки
            Item {
                visible: !th.rings
                anchors.fill: parent
                Rectangle { x: 66; y: 20; width: 36; height: 72; radius: 7; color: "#0c0c0b"; border.width: 1; border.color: "#34322d" }
                Rectangle { x: 75; y: 44; width: 18; height: 18; radius: 9; color: "transparent"; border.width: 1.5; border.color: Theme.text }
                Rectangle { x: 16; y: 42; width: 44; height: 1; color: Theme.dim }
                Rectangle { x: 108; y: 66; width: 44; height: 1; color: Theme.dim }
                Repeater {
                    model: 5
                    Item {
                        required property int index
                        y: 108 + index * 18
                        Rectangle { x: 16; y: 0; width: 136; height: 1; color: Theme.surfaceHigh }
                        Rectangle { x: 16; y: 7; width: 6; height: 6; radius: 3; color: index === 0 ? Theme.amber : Theme.dim }
                        Rectangle { x: 30; y: 8; width: 44 + (index % 3) * 12; height: 4; radius: 2; color: Theme.muted }
                    }
                }
            }
            // «Кольца»: три кольца и две карточки
            Item {
                visible: th.rings
                anchors.fill: parent
                Repeater {
                    model: 3
                    Rectangle {
                        required property int index
                        x: 18 + index * 48; y: 34
                        width: 36; height: 36; radius: 18
                        color: "transparent"
                        border.width: 4
                        border.color: index === 0 ? Theme.amber : Theme.surfaceHigh
                    }
                }
                Rectangle { x: 14; y: 100; width: 140; height: 44; radius: 10; color: Theme.surface }
                Rectangle { x: 14; y: 150; width: 140; height: 44; radius: 10; color: Theme.surface }
                Repeater {
                    model: 4
                    Rectangle {
                        required property int index
                        x: 26; y: 112 + (index % 2) * 16 + Math.floor(index / 2) * 50
                        width: 60 + (index % 2) * 20; height: 4; radius: 2
                        color: Theme.muted
                    }
                }
            }
        }
        Text {
            y: 220
            anchors.horizontalCenter: parent.horizontalCenter
            text: th.name
            font.family: Theme.soft
            font.variableAxes: Theme.softAxes
            font.pixelSize: 19
            font.weight: Font.Medium
            color: th.sel ? Theme.amber : Theme.text
        }
        Text {
            y: 246
            anchors.horizontalCenter: parent.horizontalCenter
            text: th.sub
            font.family: Theme.soft
            font.variableAxes: Theme.softAxes
            font.pixelSize: 13
            color: Theme.muted
        }
        TapHandler { onTapped: th.picked() }
    }

    signal wallRequested(string file)
    onVisibleChanged: if (visible) naomiWallpaper.rescan()

    Item {   // обои главного экрана
        width: parent.width
        height: 268
        Text {
            text: Lang.t("Обои главного экрана", "Home screen wallpaper")
            font.family: Theme.soft
            font.variableAxes: Theme.softAxes
            font.pixelSize: 16
            color: Theme.muted
        }
        Text {
            anchors.right: parent.right
            y: 2
            text: naomiWallpaper.current.toString() !== "" ? Lang.sys(naomiWallpaper.info) : Lang.t("нет", "none")
            font.family: Theme.soft
            font.variableAxes: Theme.softAxes
            font.pixelSize: 13
            color: Theme.dim
        }
        Flickable {
            y: 32
            width: parent.width
            height: 160
            contentWidth: wallRow.width
            flickableDirection: Flickable.HorizontalFlick
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            Row {
                id: wallRow
                spacing: 10
                Rectangle {   // без обоев: чёрный экран
                    readonly property bool sel: naomiWallpaper.current.toString() === ""
                    width: 74; height: 160
                    radius: 10
                    color: "#000000"
                    border.width: sel ? 2.5 : 1.5
                    border.color: sel ? Theme.amber : "#34322d"
                    Text {
                        anchors.centerIn: parent
                        text: Lang.t("нет", "none")
                        font.family: Theme.soft
                        font.variableAxes: Theme.softAxes
                        font.pixelSize: 15
                        color: parent.sel ? Theme.amber : Theme.muted
                    }
                    TapHandler { onTapped: naomiWallpaper.clear() }
                }
                Repeater {
                    model: naomiWallpaper.pictures
                    delegate: Rectangle {
                        id: tile
                        required property string modelData
                        readonly property bool sel: naomiWallpaper.current.toString() !== "" && naomiWallpaper.file === modelData
                        width: 74; height: 160
                        radius: 10
                        color: Theme.surface
                        // стоящие обои показываем вырезкой — как на главном; остальные — серединой исходника
                        Image {
                            anchors.fill: parent
                            anchors.margins: 4
                            source: tile.sel ? naomiWallpaper.current : naomiWallpaper.base + encodeURIComponent(tile.modelData)
                            sourceSize.height: Math.round(160 * naomiDensity)
                            fillMode: Image.PreserveAspectCrop
                            autoTransform: true
                            asynchronous: true
                            clip: true
                        }
                        Rectangle {
                            anchors.fill: parent
                            radius: parent.radius
                            color: "transparent"
                            border.width: tile.sel ? 2.5 : 1.5
                            border.color: tile.sel ? Theme.amber : "#34322d"
                        }
                        TapHandler { onTapped: page.wallRequested(tile.modelData) }
                    }
                }
            }
        }
        Item {   // яркость обоев: 20…100 % (Theme.look.wallBright; ShellView кладёт поверх обоев чёрный слой)
            y: 204
            width: parent.width; height: 50
            opacity: naomiWallpaper.current.toString() !== "" ? 1 : 0.4
            SetIcon { anchors.verticalCenter: parent.verticalCenter; name: "brightness_6"; color: Theme.muted }
            NSlider {
                anchors.left: parent.left; anchors.leftMargin: 40
                anchors.right: brightText.left; anchors.rightMargin: 14
                anchors.verticalCenter: parent.verticalCenter
                value: Theme.look.wallBright            // бегунок стоит там же, где проценты; темнее 20 % не бывает
                onMoved: (v) => Theme.look.wallBright = Math.max(0.2, v)
            }
            Text {
                id: brightText
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                width: 46
                horizontalAlignment: Text.AlignRight
                text: Lang.num(Theme.look.wallBright * 100, 0) + " %"
                font.family: Theme.soft
                font.variableAxes: Theme.softAxes
                font.pixelSize: 15
                font.features: ({ "tnum": 1 })
                color: Theme.dim
            }
        }
    }
    Row {
        width: parent.width
        spacing: width - 2 * 168
        Thumb {
            name: Lang.t("Витрина", "Showcase"); sub: Lang.t("телефон и список", "phone and list")
            sel: Theme.look.settings !== "rings"
            onPicked: Theme.look.settings = "showcase"
        }
        Thumb {
            rings: true
            name: Lang.t("Кольца", "Rings"); sub: Lang.t("три кольца и группы", "three rings and groups")
            sel: Theme.look.settings === "rings"
            onPicked: Theme.look.settings = "rings"
        }
    }
    Item { width: 1; height: 18 }
    Item {   // размытие в жесте «домой» — на пробу: стрелки листают наборы (ShellView, blurSets)
        id: blurPick
        readonly property var names: Lang.en ? ["no blur", "B1 · light, from the middle", "B2 · light, from the start",
            "B3 · medium, from the middle", "B4 · medium, from the start", "B5 · strong", "B6 · outgoing only",
            "B7 · incoming only", "B8 · asymmetric", "B9 · late focus", "B10 · instead of fading"]
            : ["без размытия", "Р1 · лёгкое, с середины", "Р2 · лёгкое, с начала",
            "Р3 · среднее, с середины", "Р4 · среднее, с начала", "Р5 · сильное", "Р6 · только уходящий",
            "Р7 · только приходящий", "Р8 · несимметричное", "Р9 · поздний фокус", "Р10 · вместо затухания"]
        function step(d) { Theme.look.homeBlur = (Theme.look.homeBlur + d + names.length) % names.length }
        width: parent.width
        height: 100
        Rectangle { width: parent.width; height: 1; color: Theme.surfaceHigh }
        Text {
            y: 12
            text: Lang.t("Размытие при выходе домой", "Blur when going home")
            font.family: Theme.soft
            font.variableAxes: Theme.softAxes
            font.pixelSize: 16
            color: Theme.muted
        }
        Text {
            y: 14
            anchors.right: parent.right
            text: Theme.look.homeBlur + Lang.t(" из ", " of ") + (blurPick.names.length - 1)
            font.family: Theme.soft
            font.variableAxes: Theme.softAxes
            font.pixelSize: 13
            color: Theme.dim
        }
        Rectangle {
            y: 40
            width: parent.width; height: 50
            radius: 16
            color: Theme.surface
            Text {
                anchors.centerIn: parent
                text: blurPick.names[Theme.look.homeBlur] ?? blurPick.names[0]
                font.family: Theme.soft
                font.variableAxes: Theme.softAxes
                font.pixelSize: 16
                color: Theme.look.homeBlur > 0 ? Theme.amber : Theme.text
            }
            Item {
                width: 64; height: parent.height
                SetIcon { anchors.centerIn: parent; name: "chevron_left"; color: Theme.text }
                TapHandler { onTapped: blurPick.step(-1) }
            }
            Item {
                anchors.right: parent.right
                width: 64; height: parent.height
                SetIcon { anchors.centerIn: parent; name: "chevron_right"; color: Theme.text }
                TapHandler { onTapped: blurPick.step(1) }
            }
        }
    }
    Item {
        width: parent.width
        height: 68
        Rectangle { width: parent.width; height: 1; color: Theme.surfaceHigh }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: Lang.t("Цвет акцента", "Accent color")
            font.family: Theme.soft
            font.variableAxes: Theme.softAxes
            font.pixelSize: 20
            color: Theme.text
        }
        Row {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: 10
            Repeater {
                model: [{ id: "amber", color: "#d8b25a" }, { id: "teal", color: "#63b6b0" }, { id: "white", color: "#ece9e3" }]
                delegate: Rectangle {
                    id: dot
                    required property var modelData
                    readonly property bool sel: Theme.look.accent === modelData.id
                    width: 44; height: 44; radius: 22
                    color: "transparent"
                    border.width: 2
                    border.color: sel ? Theme.text : "transparent"
                    Rectangle { anchors.centerIn: parent; width: 32; height: 32; radius: 16; color: dot.modelData.color }
                    TapHandler { onTapped: Theme.look.accent = dot.modelData.id }
                }
            }
        }
    }
}
