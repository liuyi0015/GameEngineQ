#version 450
// 3D 线性视空间深度可视化：近黑远白，把相机正前方距离映射到灰度（调 near/far 与遮挡关系用）。
// 片元参数（16 个 float）：
//   p0.x = 映射最大视空间距离（默认 50.0，超过则全白）
layout(location = 0) in vec3 inWorldPos;
layout(location = 1) in vec4 inColor;
layout(location = 2) in float inViewDepth;
layout(location = 0) out vec4 fragColor;

layout(set = 3, binding = 0) uniform LightParams {
    vec4 p0;
    vec4 p1;
    vec4 p2;
    vec4 p3;
} lp;

void main() {
    float maxDist = max(lp.p0.x, 0.001);
    float t = clamp(inViewDepth / maxDist, 0.0, 1.0);
    fragColor = vec4(vec3(t), 1.0);
}
