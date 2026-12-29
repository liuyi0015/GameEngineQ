#version 450
// 无光照粒子：贴图 × 顶点色 × 材质叠色，并用 UV 生成软边圆形，避免白图时显示成实心方块。
layout(set = 2, binding = 0) uniform sampler2D texSampler;
layout(location = 0) in vec3 inWorldPos;
layout(location = 1) in vec4 inColor;
layout(location = 2) in vec3 inNormal;
layout(location = 3) in vec2 inUV;
layout(location = 4) in float inViewDepth;
layout(location = 0) out vec4 fragColor;

layout(set = 3, binding = 0) uniform Params {
    vec4 p0;
    vec4 p1;
    vec4 p2;
    vec4 p3;
} params;

void main() {
    const float radius = length(inUV * 2.0 - 1.0);
    const float mask = 1.0 - smoothstep(0.65, 1.0, radius);
    vec4 color = texture(texSampler, inUV) * inColor * params.p0;
    color.rgb *= max(params.p1.x, 0.0); // HDR 发光倍率：Alpha 默认 1，Additive 默认 2.4
    color.a *= mask;
    if (color.a <= 0.001) discard;
    fragColor = color;
}
