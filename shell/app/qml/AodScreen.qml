// AOD («экран всегда включён»). С 2 декабря 2026 — свой экран: тонкие часы столбиком и дата на чёрном (вид выбран
// владельцем из десяти макетов — А3 «Столбиком», шрифт тоньше; docs/mockups/settings-mockups.html). Вход с главного
// и выход — перетекание на месте, без движения: чёрный и часы проявляются по ходу amount, главный под ними гаснет;
// выход — в зеркале. С программы — через чёрный, как раньше. Часы стоят на месте и во время перехода; против
// выгорания сдвигаются раз в минуту по кругу из 8 точек радиусом 4 dp. Главный под часами не сдвигается.
// Свой экран Always On проекта студии (screen), если он есть, показывается вместо часов — как раньше.
//
// Прежнее описание (притушенный главный; так было до 2 декабря 2026, часть про проект и вторую ступень верна):
// AOD («экран всегда включён») — главный экран, притушенный на месте. Экрана блокировки нет (решение пользователя,
// 12 ноября 2026: «главный экран просто потухает до той яркости, что была у блокировки, без деформации»): копии нет —
// это слой поверх всего, а под ним живой главный. Чёрный поверх сгущается до 0,4, обои под главным — ещё на 35 %
// темнее (ShellView), яркость панели падает до уровня AOD (naomiPower). Будят касание экрана, датчик отпечатка и
// кнопка питания — на главный (docs/SHELL.md «AOD»).
// amount — ход перехода (naomiPower.aodAmount), вид выбирается в начале входа:
// - с главного (homeUnder: на экране главный, без программы и шторки) — на месте: чёрный 0,4 × ход;
// - с программы, экрана проекта, шторки — через чёрный: всё гаснет в чёрный за первые 35 % пути — тут covered():
//   оболочка под чёрным уходит на главный (программа живёт дальше, как после «домой»), — а главный проявляется уже
//   притушенным за остальные 65 %. Выход из AOD — всегда с главного, на месте.
// Свой экран Always On у проекта (screen — готовый экран «Always On» студии) — через чёрный в обе стороны: он на
// чёрном, со сдвигом против выгорания, без притушения.
// Сдвиг против выгорания у главного — у его слоёв (не у обоев и панели «Background»): по кругу из 8 точек радиусом
// 4 dp, шаг — минута, от места, где они стояли в начале AOD (shiftX, shiftY — разница), × ход: на входе и выходе
// ничего не сдвигается. Кадр — раз в минуту. Вторая ступень (deep: панель в малом питании, naomiPower.deep) — обоев и
// панели «Background» нет, слои на чёрном (wallIn): гаснут сразу, в кадре ухода в малое питание (панель мигает при
// смене режима), возвращаются (сдвинули телефон) — за 0,5 с.
import QtQuick
import Naomi.Ui
import Naomi.Screens

Item {
    id: root
    property date now: new Date()
    property real amount: 1
    property bool homeUnder: true        // на экране главный: AOD — на месте
    property var screen: null            // свой экран Always On проекта (null — притушенный главный)
    property bool deep: false            // вторая ступень: панель в малом питании
    signal covered()                     // через чёрный: экран уже чёрный — оболочке пора на главный

    // обои и панель «Background» на второй ступени: 0 — нет; из неё — проявляются
    property real wallIn: 1
    onDeepChanged: {
        if (deep) { wallBack.stop(); wallIn = 0 }
        else wallBack.restart()
    }
    NumberAnimation { id: wallBack; target: root; property: "wallIn"; from: 0; to: 1; duration: 500; easing.type: Easing.OutCubic }

    // вид перехода — в его начале; в AOD выход — с главного на месте (свой экран — через чёрный)
    property bool viaBlack: false
    property real was: 0
    readonly property int step: (now.getHours() * 60 + now.getMinutes()) % 8
    property int step0: 0
    Component.onCompleted: step0 = step
    onAmountChanged: {
        if (was <= 0 && amount > 0) {
            viaBlack = screen !== null || !homeUnder
            step0 = step
        }
        if (viaBlack && was < 0.35 && amount >= 0.35) covered()
        if (amount >= 1 || amount <= 0) viaBlack = screen !== null && amount > 0
        was = amount
    }
    readonly property bool clock: screen === null      // свои часы (нет экрана Always On у проекта)
    // сдвиг слоёв главного против выгорания: от места в начале AOD, × ход (с часами главный не виден — не двигаем)
    readonly property real shiftX: clock ? 0 : (Math.round(4 * Math.cos(step * Math.PI / 4)) - Math.round(4 * Math.cos(step0 * Math.PI / 4))) * amount
    readonly property real shiftY: clock ? 0 : (Math.round(4 * Math.sin(step * Math.PI / 4)) - Math.round(4 * Math.sin(step0 * Math.PI / 4))) * amount

    Rectangle {   // чёрный: притушить главный; через чёрный — сначала весь, потом до 0,4
        anchors.fill: parent
        color: Theme.canvas
        opacity: root.screen !== null ? Math.min(1, root.amount / 0.35)
               : root.viaBlack ? Math.min(1, root.amount / 0.35)     // с программы: сначала всё в чёрный
               // с главного и обратно: на месте. Часов нет уже к 0,4 хода; чёрный сходит между 0,7 и 0,3 — главный
               // экран проявляется вдвое быстрее, чем раньше (просьба владельца, 2 декабря 2026)
               : Math.max(0, Math.min(1, (root.amount - 0.3) / 0.4))
    }
    Item {   // часы столбиком и дата
        id: face
        readonly property var thin: ({ "ROND": 100, "wght": 100 })
        width: root.width; height: root.height
        visible: root.clock && opacity > 0
        // на выходе часы гаснут первыми (к 0,4 хода их уже нет), главный экран проявляется после — почти не
        // накладываются; на входе — в зеркале: сначала темнеет, потом проявляются часы
        opacity: root.viaBlack ? Math.max(0, (root.amount - 0.35) / 0.65) : Math.max(0, (root.amount - 0.4) / 0.6)
        x: Math.round(4 * Math.cos(root.step * Math.PI / 4))
        y: Math.round(4 * Math.sin(root.step * Math.PI / 4))
        Column {
            anchors.horizontalCenter: parent.horizontalCenter
            y: Math.round((parent.height - 110 - height) / 2)
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                height: 186
                verticalAlignment: Text.AlignVCenter
                text: Qt.formatTime(root.now, "HH")
                font.family: Theme.soft
                font.variableAxes: face.thin
                font.pixelSize: 210
                font.letterSpacing: -2
                color: "#c9c5bc"
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                height: 186
                verticalAlignment: Text.AlignVCenter
                text: Qt.formatTime(root.now, "mm")
                font.family: Theme.soft
                font.variableAxes: face.thin
                font.pixelSize: 210
                font.letterSpacing: -2
                color: "#8d887e"
            }
            Item { width: 1; height: 30 }
            Caps {
                anchors.horizontalCenter: parent.horizontalCenter
                text: Lang.longDate(root.now)
                font.pixelSize: 12
                font.letterSpacing: 2.4
                color: Theme.dim
            }
        }
    }
    Item {   // свой экран Always On проекта
        width: root.width; height: root.height
        visible: root.screen !== null && opacity > 0
        opacity: Math.max(0, (root.amount - 0.35) / 0.65)
        x: Math.round(4 * Math.cos(root.step * Math.PI / 4))
        y: Math.round(4 * Math.sin(root.step * Math.PI / 4))
        ScreenView {
            scr: root.screen
            device: ({ w: root.width, h: root.height, radius: 0, cutout: null })
            bezel: "transparent"
            now: root.now
        }
    }
}
