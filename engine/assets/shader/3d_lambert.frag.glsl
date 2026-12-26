#version 450
// 3D Lambert 漫反射 + 环境光（使用屏幕导数求面法线，即插即用于 pos+color 顶点格式，低多边形呈 flat shading）。
// 片元参数（passRecipeMap["frag_params"] 16 个 float，共 64 字节）：
//   p0.xyz = 指向平行光的方向向量（默认 0.4, 0.8, 0.45），p0.w = 光强（默认 1.0）
//   p1.xyz = 环境光颜色系数（默认 0.22, 0.22, 0.25）
//   p2.xyz = 相机世界位置（用于法线双面朝向修正，默认 0, 5, 10）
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
    vec3 viewDir = normalize(lp.p2.xyz - inWorldPos);
    vec3 n = normalize(cross(dFdx(inWorldPos), dFdy(inWorldPos)));
    if (dot(n, viewDir) < 0.0) n = -n; // 双面光照：法线翻向观察者一侧

    vec3 l = normalize(lp.p0.xyz);
    float ndotl = max(dot(n, l), 0.0) * max(lp.p0.w, 0.0);
    vec3 lit = inColor.rgb * (lp.p1.xyz + ndotl);
    fragColor = vec4(lit, inColor.a);
}
