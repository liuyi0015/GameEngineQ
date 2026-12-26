#version 450
// 3D 顶点色片元：直接输出插值后的顶点颜色（与 3d_color.vert 配对）。
layout(location = 0) in vec4 inColor;
layout(location = 0) out vec4 color;

void main() {
    color = inColor;
}
