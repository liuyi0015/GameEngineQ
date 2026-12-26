#version 450
// 3D 边缘光（菲涅尔 Rim Light）：基础漫反射上叠加视角掠射角发光，适合选中高亮/卡通角色轮廓。
// 片元参数（16 个 float）：
//   p0.xyz = 指向光源方向（默认 0.4,0.8,0.45）
//   p1.xyz = 环境光系数（默认 0.2）
//   p2.xyz = 相机世界位置（默认 0,5,10）
//   p3.xyz = 边缘光颜色（默认 0.3, 0.8, 1.0），p3.w = 边缘锐度指数（默认 3.0）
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
    vec3 n = normalize(cross(dFdx(inWorldPos), dFdy(inWorldPos)));
    vec3 v = normalize(lp.p2.xyz - inWorldPos);
    if (dot(n, v) < 0.0) n = -n;

    vec3 l = normalize(lp.p0.xyz);
    float diffuse = max(dot(n, l), 0.0);
    float rim = pow(1.0 - clamp(dot(n, v), 0.0, 1.0), max(lp.p3.w, 0.5));

    vec3 lit = inColor.rgb * (lp.p1.xyz + diffuse * 0.85) + lp.p3.xyz * rim;
    fragColor = vec4(lit, inColor.a);
}
