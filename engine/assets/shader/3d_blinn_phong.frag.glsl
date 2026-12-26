#version 450
// 3D Blinn-Phong 光照（环境光 + 漫反射 + 镜面高光，面法线 flat shading）。
// 片元参数（16 个 float）：
//   p0.xyz = 指向光源方向（默认 0.4,0.8,0.45），p0.w = 光强（默认 1.0）
//   p1.xyz = 环境光系数（默认 0.2），p1.w = 高光锐度 shininess（默认 32）
//   p2.xyz = 相机世界位置（默认 0,5,10），p2.w = 高光强度（默认 0.5）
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
    vec3 h = normalize(l + v);
    float diffuse = max(dot(n, l), 0.0) * max(lp.p0.w, 0.0);
    float spec = pow(max(dot(n, h), 0.0), max(lp.p1.w, 1.0)) * max(lp.p2.w, 0.0) * step(0.001, diffuse);

    vec3 lit = inColor.rgb * (lp.p1.xyz + diffuse) + vec3(spec);
    fragColor = vec4(lit, inColor.a);
}
