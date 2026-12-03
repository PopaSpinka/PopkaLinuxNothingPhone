#version 440
// Нарастающее размытие у края экрана (Naomi.Ui/EdgeBlur): радиус размытия растёт снизу вверх — у нижнего края
// полосы картинка резкая, у верхнего размыта сильнее всего, как под названием в «Фото» на iPhone. Это настоящее
// размытие с переменным радиусом, а не размытая картинка, проступающая поверх резкой (та давала белёсую пелену).
// Размытие по Гауссу в два прохода одним и тем же шейдером: сначала по горизонтали, потом по вертикали (step —
// один шаг текстуры вдоль нужной оси). Работает на уменьшенной текстуре, поэтому 25 выборок хватает на большой радиус.
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 step;       // шаг в координатах текстуры: (1/ширина, 0) или (0, 1/высота)
    float radius;    // наибольший радиус (у верхнего края), в шагах
    float last;      // 1 — последний проход: у нижнего края полоса прозрачна (под ней — резкая картинка)
};
layout(binding = 1) uniform sampler2D source;

// сила размытия по высоте: u = 0 — нижний край полосы, 1 — верхний. Дуга: в нижней трети — едва заметно (четверть
// силы набирается плавно к середине), основное — в верхней половине
float strength(float u) {
    float soft = pow(clamp(u / 0.5, 0.0, 1.0), 1.5);
    float hard = pow(clamp((u - 0.3) / 0.5, 0.0, 1.0), 2.0);
    return 0.25 * soft + 0.75 * hard;
}

void main() {
    float k = strength(1.0 - qt_TexCoord0.y);
    float r = radius * k;
    vec4 sum = vec4(0.0);
    float total = 0.0;
    for (int i = -12; i <= 12; i++) {
        float t = float(i) / 12.0;              // −1…1 по радиусу
        float w = exp(-4.5 * t * t);            // радиус — три «сигмы»
        sum += texture(source, qt_TexCoord0 + step * (t * r)) * w;
        total += w;
    }
    vec4 c = sum / total;
    if (last > 0.5) {
        // пустое место между плитками — чёрное, а не прозрачное; у нижнего края полоса плавно исчезает
        float a = smoothstep(0.0, 0.1, k);
        fragColor = vec4(c.rgb, 1.0) * a * qt_Opacity;
    } else {
        fragColor = c;
    }
}
