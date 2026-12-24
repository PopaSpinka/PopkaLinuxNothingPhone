#version 440
// Раскрытие из точки (Naomi.Ui/Reveal): картинка видна внутри круга с мягким краем — в центре целиком, к радиусу
// плавно сходит в прозрачное (последние 40 % радиуса). Круг растёт — картинка «разливается» из точки, чёткой
// границы на экране нет. Так программа открывается из своего значка на главном экране (ShellView).
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 size;       // размер картинки, точки
    vec2 center;     // центр круга, точки
    float radius;    // радиус, точки: за ним — прозрачно
};
layout(binding = 1) uniform sampler2D source;

void main() {
    float d = distance(qt_TexCoord0 * size, center);
    float m = 1.0 - smoothstep(0.6 * radius, radius, d);
    fragColor = texture(source, qt_TexCoord0) * (m * qt_Opacity);
}
