#version 450
// 无顶点缓冲的全屏三角形。
layout(location = 0) out vec2 outUV;

void main() {
    vec2 position = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));
    // SDL_GPU 离屏颜色纹理的 V 原点与全屏三角形 NDC Y 方向相反；翻转 V，避免最终 3D 画面上下颠倒。
    outUV = vec2(position.x, 1.0 - position.y);
    gl_Position = vec4(position * 2.0 - 1.0, 0.0, 1.0);
}
