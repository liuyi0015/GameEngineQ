#version 450
// 2D 贴图乘色（色调/透明度）：用于受击变色、队伍染色、渐隐。
// 片元参数（passRecipeMap["frag_params"] 前 8 个 float，共 32 字节）：
//   p0 = tintColor RGBA（默认 1,1,1,1）
//   p1 = 预留
layout(set = 2, binding = 0) uniform sampler2D texSampler;
layout(location = 0) in vec2 in_uv;
layout(location = 0) out vec4 fragColor;

layout(set = 3, binding = 0) uniform Params2D {
    vec4 p0;
    vec4 p1;
} params;

void main() {
    fragColor = texture(texSampler, in_uv) * params.p0;
}
