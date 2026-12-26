#version 450
// 3D 漫反射光照 + 线性距离雾（按视空间距离线性混入雾色，适合场景纵深与远景淡出）。
// 片元参数（16 个 float）：
//   p0.xyz = 指向光源方向（默认 0.4,0.8,0.45）
//   p1.xyz = 环境光系数（默认 0.22）
//   p2.xyz = 雾颜色（默认 0.55, 0.65, 0.75）
//   p3.x = 雾起始距离（默认 20.0），p3.y = 雾完全遮蔽距离（默认 80.0）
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
    vec3 l = normalize(lp.p0.xyz);
    float ndotl = abs(dot(n, l)); // 无相机参数依赖的稳定漫反射强度

    vec3 lit = inColor.rgb * (lp.p1.xyz + ndotl * 0.85);
    float start = max(lp.p3.x, 0.0);
    float end = max(lp.p3.y, start + 0.001);
    float fogFactor = clamp((inViewDepth - start) / (end - start), 0.0, 1.0);

    fragColor = vec4(mix(lit, lp.p2.xyz, fogFactor), inColor.a);
}
