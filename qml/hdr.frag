#version 440
// Turns the interface from ordinary sRGB into HDR10 (BT.2020 primaries, PQ),
// with white at 203 nits, where mpv puts the white of ordinary video.
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
};
layout(binding = 1) uniform sampler2D source;
void main() {
    vec4 c = texture(source, qt_TexCoord0);
    vec3 rgb = pow(clamp(c.rgb / max(c.a, 1.0 / 1024.0), 0.0, 1.0), vec3(2.2));
    rgb = vec3(dot(rgb, vec3(0.6274, 0.3293, 0.0433)),
               dot(rgb, vec3(0.0691, 0.9195, 0.0114)),
               dot(rgb, vec3(0.0164, 0.0880, 0.8956)));
    vec3 y = pow(rgb * 203.0 / 10000.0, vec3(0.1593017578125));
    vec3 pq = pow((0.8359375 + 18.8515625 * y) / (1.0 + 18.6875 * y), vec3(78.84375));
    // Pure black must be exactly zero, not the curve's tiny offset.
    pq *= step(vec3(1e-7), rgb);
    fragColor = vec4(pq * c.a, c.a) * qt_Opacity;
}
