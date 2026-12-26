#version 450
// 3D 光照/调试共用顶点着色器：兼容 Render3DPass 现有顶点布局（location 0: pos float3, location 1: color float4）。
// 输出世界坐标与视空间深度供光照、雾和深度可视化使用；法线由片元屏幕导数（dFdx/dFdy）求得面法线。
layout(location = 0) in vec3 Position;
layout(location = 1) in vec4 incolor;

layout(set = 1, binding = 0) uniform MVP {
    mat4 model;
    mat4 view;
    mat4 proj;
} mvp;

layout(location = 0) out vec3 outWorldPos;
layout(location = 1) out vec4 outColor;
layout(location = 2) out float outViewDepth;

void main() {
    vec4 worldPos = mvp.model * vec4(Position, 1.0);
    vec4 viewPos = mvp.view * worldPos;
    gl_Position = mvp.proj * viewPos;
    outWorldPos = worldPos.xyz;
    outColor = incolor;
    outViewDepth = -viewPos.z; // 相机前方为正距离
}
