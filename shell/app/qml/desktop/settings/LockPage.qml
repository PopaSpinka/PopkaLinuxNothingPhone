// «Настройки» → «Экран» → «Без дока»: что монитор приставки показывает без телефона (docs/PI.md, «Без дока») — часы на
// обоях или одни обои, и где они: часы на рисунке монитора тащат мышью (просьба пользователя 17 ноября 2026: «схватить
// часы… и двигать куда я захочу»), «На место» — слева сверху, как было; через сколько без дела стол уходит сам (ни мыши,
// ни клавиш, ни звука; просьба 19 ноября 2026: «выход из режима рабочего стола… 10, 30, час, никогда»; по умолчанию —
// никогда; считает телефон, StreamService::checkIdleExit); что с монитором без дела — сон (сигнала нет) или
// приглушение до доли яркости (просьба пользователя 19 ноября 2026: «чтобы можно было выбрать сон как щас и
// приглушение экрана»; яркость — по DDC/CI) — и через сколько (без клавиш; по умолчанию 30 минут), «Тест» — то же сразу:
// стол уходит, через 1,5 с монитор спит или тускнеет (просьба того же дня: «протестить, не ожидая 10 минут»); будит ли
// его движение мыши (стол по-прежнему возвращают клавиша или щелчок). Ведёт приставка (Screen, IdleTest).
import QtQuick
import Naomi.Ui as Ui
import ".."

Item {
    id: page
    property var sw
    readonly property var s: sw.screen
    implicitHeight: col.height
    readonly property var times: [[600, Ui.Lang.t("10 мин", "10 min")], [1800, Ui.Lang.t("30 мин", "30 min")], [3600, Ui.Lang.t("1 час", "1 hour")], [0, Ui.Lang.t("Никогда", "Never")]]

    component Seg: NButton { height: 30 }
    component Label: Text {
        font.family: DeskStyle.mono
        font.pixelSize: 12
        font.letterSpacing: 12 * 0.12
        color: DeskStyle.muted
    }
    component Line: Rectangle { height: 1; color: DeskStyle.amberA(DeskStyle.line) }

    Column {
        id: col
        width: page.width
        spacing: 16

        Item {
            width: col.width
            height: 30
            BackButton { id: back; text: Ui.Lang.t("Экран", "Display"); onClicked: page.sw.page = "screen" }
            Head {
                x: back.width + 14; y: (30 - height) / 2
                width: col.width - x
                title: Ui.Lang.t("БЕЗ ДОКА", "UNDOCKED")
                info: (page.s.clock ? Ui.Lang.t("часы", "clock") : Ui.Lang.t("одни обои", "wallpaper only"))
                      + (page.s.exitAfter > 0 ? Ui.Lang.t(" · выход через ", " · exit after ") + page.sw.minutesWord(page.s.exitAfter) : "")
                      + " · " + page.sw.sleepWord(page.s.sleep, page.s.dim)
            }
        }
        Row {
            spacing: 24
            Column {
                width: 300
                spacing: 10
                MonitorArt { width: 300; sw: page.sw; lock: true; draggable: true }
                Item {
                    width: 300
                    height: Math.max(placeHint.height, home.height)
                    Text {
                        id: placeHint
                        width: home.visible ? 300 - home.width - 10 : 300
                        wrapMode: Text.Wrap
                        lineHeight: 1.3
                        text: page.s.clock ? Ui.Lang.t("часы можно перетащить мышью — так они встанут на мониторе", "drag the clock with the mouse — that is where it sits on the monitor")
                                           : Ui.Lang.t("телефон ушёл — панель тает; вернулся — возвращается, кадр в кадр", "phone gone — the bar fades; back — it returns, frame for frame")
                        font.family: DeskStyle.mono
                        font.pixelSize: 12
                        color: DeskStyle.dim
                    }
                    Seg {
                        id: home
                        anchors.right: parent.right
                        visible: page.s.clock && (page.s.clockX !== 275 || page.s.clockY !== 378)
                        width: 100
                        text: Ui.Lang.t("На место", "Reset")
                        onClicked: { page.s.clockX = 275; page.s.clockY = 378 }
                    }
                }
            }
            Column {
                id: sets
                width: col.width - 324
                Item {
                    width: sets.width
                    height: 44
                    Label { height: parent.height; verticalAlignment: Text.AlignVCenter; text: Ui.Lang.t("ЧАСЫ НА ОБОЯХ", "CLOCK ON WALLPAPER") }
                    Row {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 6
                        Seg { width: 80; text: Ui.Lang.t("Выкл", "Off"); tone: page.s.clock ? "off" : "on"; onClicked: page.s.clock = false }
                        Seg { width: 80; text: Ui.Lang.t("Вкл", "On"); tone: page.s.clock ? "on" : "off"; onClicked: page.s.clock = true }
                    }
                }
                Line { width: sets.width }
                Column {   // стол без дела уходит сам
                    topPadding: 12; bottomPadding: 12
                    spacing: 9
                    Label { text: Ui.Lang.t("ВЫХОД ИЗ СТОЛА ЧЕРЕЗ", "EXIT DESKTOP AFTER") }
                    Row {
                        spacing: 6
                        Repeater {
                            model: page.times
                            delegate: Seg {
                                required property var modelData
                                width: (sets.width - 18) / 4
                                text: modelData[1]
                                tone: page.s.exitAfter === modelData[0] ? "on" : "off"
                                onClicked: page.s.exitAfter = modelData[0]
                            }
                        }
                    }
                    Text {
                        width: sets.width
                        wrapMode: Text.Wrap
                        lineHeight: 1.3
                        text: page.s.exitAfter > 0
                              ? Ui.Lang.t("ни мыши, ни клавиш, ни звука столько — стол закрывается, как «закрыть сессию». Играет музыка или видео — не закрывается", "no mouse, keys, or sound for that long — the desktop closes, like “close session”. While music or video plays, it stays open")
                              : Ui.Lang.t("стол сам не закрывается", "the desktop never closes by itself")
                        font.family: DeskStyle.mono
                        font.pixelSize: 12
                        color: DeskStyle.dim
                    }
                }
                Line { width: sets.width }
                Column {
                    topPadding: 12
                    spacing: 9
                    Item {   // «Тест» — сразу то, что будет без дела: стол уходит, монитор через 1,5 с спит или тускнеет
                        width: sets.width
                        height: 30
                        Label { height: parent.height; verticalAlignment: Text.AlignVCenter; text: Ui.Lang.t("МОНИТОР БЕЗ ДЕЛА", "MONITOR WHEN IDLE") }
                        Seg {
                            anchors.right: parent.right
                            width: 80
                            text: Ui.Lang.t("Тест", "Test")
                            enabled: page.sw.docked && page.s.sleep !== 0
                            opacity: enabled ? 1 : 0.45
                            onClicked: naomiStream.idleTest()
                        }
                    }
                    Row {
                        spacing: 6
                        Seg {
                            width: (sets.width - 6) / 2; text: Ui.Lang.t("Сон", "Sleep")
                            tone: page.s.dim ? "off" : "on"; onClicked: page.s.dim = false
                        }
                        Seg {
                            width: (sets.width - 6) / 2; text: Ui.Lang.t("Приглушение", "Dim")
                            tone: page.s.dim ? "on" : "off"; onClicked: page.s.dim = true
                        }
                    }
                }
                Column {
                    topPadding: 16; bottomPadding: 12
                    spacing: 9
                    Label { text: page.s.dim ? Ui.Lang.t("МОНИТОР ТУСКНЕЕТ ЧЕРЕЗ", "MONITOR DIMS AFTER") : Ui.Lang.t("МОНИТОР СПИТ ЧЕРЕЗ", "MONITOR SLEEPS AFTER") }
                    Row {
                        spacing: 6
                        Repeater {
                            model: page.times
                            delegate: Seg {
                                required property var modelData
                                width: (sets.width - 18) / 4
                                text: modelData[1]
                                tone: page.s.sleep === modelData[0] ? "on" : "off"
                                onClicked: page.s.sleep = modelData[0]
                            }
                        }
                    }
                }
                Item {   // до какой яркости — только у приглушения
                    visible: page.s.dim
                    width: sets.width
                    height: 28
                    opacity: page.s.sleep !== 0 ? 1 : 0.45
                    enabled: page.s.sleep !== 0
                    Label { id: dimLabel; height: parent.height; verticalAlignment: Text.AlignVCenter; text: Ui.Lang.t("ЯРКОСТЬ", "BRIGHTNESS") }
                    DeskSlider {
                        x: Math.max(84, dimLabel.width + 14)   // английская подпись длиннее
                        anchors.verticalCenter: parent.verticalCenter
                        width: sets.width - x - 56
                        from: 0; to: 100; stepSize: 5
                        value: page.s.dimLevel
                        onMoved: (v) => page.s.dimLevel = v
                    }
                    Text {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        text: page.s.dimLevel + Ui.Lang.t(" %", "%")
                        font.family: DeskStyle.mono
                        font.pixelSize: 13
                        color: DeskStyle.text
                    }
                }
                Text {
                    visible: page.s.dim
                    width: sets.width
                    topPadding: 6; bottomPadding: 12
                    wrapMode: Text.Wrap
                    lineHeight: 1.3
                    text: page.sw.monitor.ddc === 0
                          ? Ui.Lang.t("монитор не отвечает по DDC/CI — включите DDC/CI в его меню; пока вместо приглушения — сон", "the monitor does not answer over DDC/CI — enable DDC/CI in its menu; until then it sleeps instead of dimming")
                          : Ui.Lang.t("до стольких % яркости монитора (он и так тусклее — не трогает); разбудили — прежняя яркость сразу", "down to this % of monitor brightness (already dimmer — left alone); on wake the old brightness is back at once")
                    font.family: DeskStyle.mono
                    font.pixelSize: 12
                    color: page.sw.monitor.ddc === 0 ? DeskStyle.amber : DeskStyle.dim
                }
                Line { width: sets.width }
                Column {
                    topPadding: 12; bottomPadding: 12
                    spacing: 9
                    Label { text: Ui.Lang.t("БУДИТЬ МОНИТОР", "WAKE MONITOR") }
                    Row {
                        spacing: 6
                        Seg {
                            width: (sets.width - 6) / 2; text: Ui.Lang.t("Клавиша, щелчок", "Key, click")
                            tone: page.s.wakeMove ? "off" : "on"; onClicked: page.s.wakeMove = false
                        }
                        Seg {
                            width: (sets.width - 6) / 2; text: Ui.Lang.t("И движение мыши", "+ Mouse move")
                            tone: page.s.wakeMove ? "on" : "off"; onClicked: page.s.wakeMove = true
                        }
                    }
                }
                Text {
                    width: sets.width
                    wrapMode: Text.Wrap
                    lineHeight: 1.3
                    text: (page.s.wakeMove ? Ui.Lang.t("движение мыши будит монитор, стол возвращают клавиша или щелчок", "mouse movement wakes the monitor; a key or click brings the desktop back")
                                           : Ui.Lang.t("движение мыши не будит — задели стол, монитор ", "mouse movement does not wake it — bump the desk and the monitor ")
                                             + (page.s.dim ? Ui.Lang.t("тусклый", "stays dim") : Ui.Lang.t("спит", "sleeps on")) + Ui.Lang.t(" дальше; будят клавиша и щелчок", "; a key or click wakes it"))
                          + (page.s.dim ? "" : Ui.Lang.t(". После сна стол — через 2,5 с: монитору надо поймать сигнал", ". After sleep the desktop is back in 2.5 s: the monitor has to catch the signal"))
                    font.family: DeskStyle.mono
                    font.pixelSize: 12
                    color: DeskStyle.muted
                }
            }
        }
    }
}
