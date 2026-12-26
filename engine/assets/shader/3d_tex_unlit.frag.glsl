#version 450
// 3D 纯贴图直出（不做光照计算，用于 UI 面板、天空盒或排查 UV/贴图本身）。
// 贴图槽位：set=2, binding=0。
// 片元参数：p0 = RGBA 叠色（默认 1,1,1,1）。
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
    fragColor = texture(texSampler, inUV) * inColor * params.p0;
}
