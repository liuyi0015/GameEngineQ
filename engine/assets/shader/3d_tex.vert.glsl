#version 450
// 3D 标准顶点（位置 + 顶点色 + 法线 + UV）共用顶点着色器，与 Vertex3D 的 48B 布局一一对应：
//   location 0: pos float3 (offset 0), location 1: color float4 (offset 12)
//   location 2: normal float3 (offset 28), location 3: uv float2 (offset 40)
// 与旧 3d_lit.vert 的区别：法线直接来自顶点属性（平滑法线），并输出 UV 供贴图采样。
layout(location = 0) in vec3 Position;
layout(location = 1) in vec4 incolor;
layout(location = 2) in vec3 inormal;
layout(location = 3) in vec2 iuv;

// SDL GPU 约定：顶点 uniform buffer 位于 set=1，槽位 0 对应 binding=0（MVP 三个 mat4）。
layout(set = 1, binding = 0) uniform MVP {
    mat4 model;
    mat4 view;
    mat4 proj;
} mvp;

layout(location = 0) out vec3 outWorldPos;
layout(location = 1) out vec4 outColor;
layout(location = 2) out vec3 outNormal;
layout(location = 3) out vec2 outUV;
layout(location = 4) out float outViewDepth;

void main() {
    vec4 worldPos = mvp.model * vec4(Position, 1.0);
    vec4 viewPos = mvp.view * worldPos;
    gl_Position = mvp.proj * viewPos;
    outWorldPos = worldPos.xyz;
    outColor = incolor;
    // 逆转置矩阵修正非均匀缩放下的法线方向；片元内再做归一化。
    outNormal = mat3(transpose(inverse(mvp.model))) * inormal;
    outUV = iuv;
    outViewDepth = -viewPos.z; // 相机前方为正距离
}
