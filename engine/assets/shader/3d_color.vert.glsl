#version 450
// 3D 顶点色直通（与 Render3DPass 的 7-float 顶点布局 pos3 + color4 对应）。
layout(location = 0) in vec3 Position;
layout(location = 1) in vec4 incolor;

// SDL GPU 约定：顶点 uniform buffer 位于 set=1，槽位 0 对应 binding=0（MVP 三个 mat4）。
layout(set = 1, binding = 0) uniform MVP {
    mat4 model;
    mat4 view;
    mat4 proj;
} mvp;

layout(location = 0) out vec4 color;

void main() {
    gl_Position = mvp.proj * mvp.view * mvp.model * vec4(Position, 1.0);
    color = incolor;
}
