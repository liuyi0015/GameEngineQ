#version 450
// 主方向光阴影深度 Pass：只写 D32，不创建片元着色器与颜色目标。
layout(location = 0) in vec3 Position;

layout(set = 1, binding = 0) uniform ShadowMVP {
    mat4 model;
    mat4 view;
    mat4 proj;
} mvp;

void main() {
    gl_Position = mvp.proj * mvp.view * mvp.model * vec4(Position, 1.0);
}
