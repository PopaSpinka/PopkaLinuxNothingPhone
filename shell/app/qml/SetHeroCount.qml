// Верх экрана «Обновления» (макет 05 «Число», выбор владельца 2 декабря 2026, docs/mockups/update-mockups.html):
// крупное число (или слово), ряд полосок Glyph — по одной на пакет (высокие — важные) — и три числа под ними.
// Только для вида — не нажимается. Всё из прямоугольников и надписей.
import QtQuick
import Naomi.Ui

Item {
    id: hero
    property string big              // число или слово
    property string small            // подпись справа от числа: «пакетов», «из 19»
    property bool word: false        // big — слово: кегль меньше
    property var bars: []            // [{ tall, color }]
    property string caption
    property var stats: []           // три пары [значение, подпись, тревога]
    height: 300

    Text {
        id: bigText
        x: hero.word ? -3 : -6
        y: hero.word ? 34 : 0
        text: hero.big
        font.family: Theme.soft
        font.variableAxes: Theme.softAxes
        font.pixelSize: hero.word ? 76 : 148
        font.weight: 250
        font.letterSpacing: hero.word ? -2 : -4
        color: Theme.text
    }
    Text {
        anchors.left: bigText.right
        anchors.leftMargin: 10
        anchors.baseline: bigText.baseline
        visible: !hero.word
        text: hero.small
        font.family: Theme.soft
        font.variableAxes: Theme.softAxes
        font.pixelSize: 34
        font.weight: 250
        color: Theme.muted
    }
    Row {
        y: 168
        width: parent.width
        height: 50
        Repeater {
            model: hero.bars
            delegate: Item {
                required property var modelData
                width: hero.width / Math.max(1, hero.bars.length)
                height: 50
                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 4; radius: 2
                    height: modelData.tall ? 44 : 34
                    y: modelData.tall ? 6 : 16
                    color: modelData.color
                }
            }
        }
    }
    Text {
        y: 224
        width: parent.width
        elide: Text.ElideRight
        text: hero.caption
        font.family: Theme.soft
        font.variableAxes: Theme.softAxes
        font.pixelSize: 12
        color: Theme.dim
    }
    Repeater {
        model: hero.stats
        delegate: Column {
            required property var modelData
            required property int index
            y: 250
            x: index === 0 ? 0 : index === 1 ? (hero.width - width) / 2 : hero.width - width
            Text {
                anchors.right: index === 2 ? parent.right : undefined
                text: modelData[0]
                font.family: Theme.soft
                font.variableAxes: Theme.softAxes
                font.pixelSize: 26
                font.weight: Font.Medium
                color: modelData[2] ? Theme.bad : Theme.text
            }
            Caps {
                anchors.right: index === 2 ? parent.right : undefined
                text: modelData[1]
                color: Theme.muted
                font.pixelSize: 11
                font.letterSpacing: 1.3
            }
        }
    }
}
