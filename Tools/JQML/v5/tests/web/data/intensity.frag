#version 440
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float intensity;
} ubuf;
void main() {
    fragColor = vec4(ubuf.intensity,0,0,1)*ubuf.qt_Opacity;
}
