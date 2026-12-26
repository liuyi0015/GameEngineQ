#version 450
// 3D 卡通阶梯光照（Toon / Cel Shading）：将漫反射量化为若干色阶。
// 片元参数（16 个 float）：
//   p0.xyz = 指向光源方向（默认 0.4,0.8,0.45）
//   p1.xyz = 环境光系数（默认 0.25）
//   p2.xyz = 相机世界位置（用于法线朝向修正，默认 0,5,10）
//   p3.w = 色阶数量（默认 3.0，建议 2~5）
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
    if (dot(n, viewDir) < 0.0) n = -n;

    vec3 l = normalize(lp.p0.xyz);
    float ndotl = max(dot(n, l), 0.0);
    float steps = max(lp.p3.w, 1.0);
    float band = (floor(ndotl * steps) + 0.5) / steps;

    vec3 lit = inColor.rgb * (lp.p1.xyz + band);
    fragColor = vec4(clamp(lit, 0.0, 1.0), inColor.a);
}
