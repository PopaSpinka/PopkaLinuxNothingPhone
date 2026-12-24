#version 440
// Кадр видео «Просмотра» (PreviewVideo, кадры NV12 декодера): яркость — текстура R8, цвет (U, V) — RG8 вдвое
// меньше; RGB считает матрица colorMatrix (YUV → RGB по colorimetry кадра: BT.709 / 601 / 2020, диапазон).
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    mat4 colorMatrix;
    vec4 videoRect;
    vec4 limits;  // ширина и высота холста, размер угла, доля ролика
};
layout(binding = 1) uniform sampler2D luma;
layout(binding = 2) uniform sampler2D chroma;

void main() {
    vec4 yuv = vec4(texture(luma, qt_TexCoord0).r, texture(chroma, qt_TexCoord0).rg, 1.0);
    vec3 rgb = clamp((colorMatrix * yuv).rgb, 0.0, 1.0);
    vec2 p = videoRect.xy + qt_TexCoord0 * videoRect.zw;
    vec2 end = min(videoRect.xy + videoRect.zw, limits.xy);
    if (p.y >= end.y - 3.0) {
        rgb = mix(rgb, vec3(1.0), 0.06);
        if (p.x < mix(max(videoRect.x, 0.0), end.x, limits.w))
            rgb = mix(rgb, vec3(216.0, 178.0, 90.0) / 255.0, 0.75);
    }
    // Два нижних угла DeskStyle.outline, суперэллипс пятой степени.
    float alpha = qt_Opacity;
    vec2 edge = vec2(min(p.x, limits.x - p.x), limits.y - p.y);
    float pixel = fwidth(p.y);
    if (limits.z > 0.0 && max(edge.x, edge.y) < limits.z) {
        vec2 t = 1.0 - edge / limits.z;
        vec2 t4 = t * t * t * t;
        float distanceToEdge = (1.0 - dot(t4, t)) * limits.z / (5.0 * max(length(t4), 0.001));
        alpha *= clamp(distanceToEdge / pixel + 0.5, 0.0, 1.0);
    }
    fragColor = vec4(rgb, 1.0) * alpha;
}
