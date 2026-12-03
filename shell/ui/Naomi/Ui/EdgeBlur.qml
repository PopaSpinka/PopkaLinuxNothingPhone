// Нарастающее размытие у верхнего края экрана — полоса поверх прокручиваемого содержимого: внизу полосы оно резкое,
// кверху размыто всё сильнее (как под названием в «Фото» на iPhone; просьба владельца 2 декабря 2026). Шейдер и
// дуга нарастания — shaders/edgeblur.frag.
//   source — что размывать: элемент под полосой, у которого начало координат то же, что у родителя полосы;
//   radius — радиус у верхнего края, точки.
// Устройство: полоса source снимается в текстуру (с уменьшенными копиями — mipmap), первый проход размывает по
// горизонтали в текстуру вчетверо меньше экрана, второй — по вертикали сразу на экран. Пока полоса не видна,
// ничего не снимается и не считается.
import QtQuick

Item {
    id: eb
    property Item source
    property real radius: 26
    readonly property real shrink: 4
    readonly property int tw: Math.max(1, Math.ceil(width * Screen.devicePixelRatio / shrink))
    readonly property int th: Math.max(1, Math.ceil(height * Screen.devicePixelRatio / shrink))
    readonly property real steps: radius * Screen.devicePixelRatio / shrink    // радиус в шагах малой текстуры

    ShaderEffectSource {
        id: src
        sourceItem: eb.source
        sourceRect: Qt.rect(eb.x, eb.y, eb.width, eb.height)
        mipmap: true
        smooth: true
        live: eb.visible
        visible: false
    }
    ShaderEffect {
        id: passH
        width: eb.width; height: eb.height
        property var source: src
        property vector2d step: Qt.vector2d(1 / eb.tw, 0)
        property real radius: eb.steps
        property real last: 0
        fragmentShader: Qt.resolvedUrl("shaders/edgeblur.frag.qsb")
    }
    ShaderEffectSource {
        id: mid
        sourceItem: passH
        hideSource: true
        textureSize: Qt.size(eb.tw, eb.th)
        smooth: true
        live: eb.visible
        visible: false
    }
    ShaderEffect {
        anchors.fill: parent
        property var source: mid
        property vector2d step: Qt.vector2d(0, 1 / eb.th)
        property real radius: eb.steps
        property real last: 1
        fragmentShader: Qt.resolvedUrl("shaders/edgeblur.frag.qsb")
    }
}
