#version 450
// 3D 面法线调试可视化：将屏幕导数求出的法线方向映射到 [0,1] 颜色（无需参数，排查模型绕序/朝向用）。
layout(location = 0) in vec3 inWorldPos;
layout(location = 1) in vec4 inColor;
layout(location = 2) in float inViewDepth;
layout(location = 0) out vec4 fragColor;

void main() {
    vec3 n = normalize(cross(dFdx(inWorldPos), dFdy(inWorldPos)));
    fragColor = vec4(n * 0.5 + 0.5, 1.0);
}
