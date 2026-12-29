#version 440
// Crops an image to fill its box and rounds the corners.
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float radius;
    vec2 size;
    vec2 imageSize;
};
layout(binding = 1) uniform sampler2D source;
void main() {
    float box = size.x / size.y, img = imageSize.x / imageSize.y;
    vec2 k = img > box ? vec2(box / img, 1.0) : vec2(1.0, img / box);
    vec2 p = abs(qt_TexCoord0 * size - size * 0.5) - size * 0.5 + radius;
    float d = length(max(p, 0.0)) - radius;
    fragColor = texture(source, (qt_TexCoord0 - 0.5) * k + 0.5) * clamp(0.5 - d, 0.0, 1.0) * qt_Opacity;
}
