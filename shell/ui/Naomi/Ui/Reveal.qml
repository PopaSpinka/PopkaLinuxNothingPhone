// Раскрытие из точки — эффект слоя (layer.effect): элемент виден внутри круга с мягким краем вокруг center,
// радиус radius; за радиусом прозрачно (shaders/reveal.frag). Растёт радиус — элемент «разливается» из точки.
//   center — точка в координатах элемента; radius — точки.
import QtQuick

ShaderEffect {
    property var source
    property point center
    property real radius: 0
    readonly property vector2d size: Qt.vector2d(width, height)
    fragmentShader: Qt.resolvedUrl("shaders/reveal.frag.qsb")
}
