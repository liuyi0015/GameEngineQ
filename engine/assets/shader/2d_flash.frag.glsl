#version 450
// 2D 白闪/彩闪：用于受击闪白、俄罗斯方块消行闪烁（保留原 alpha，透明像素不发光）。
// 片元参数（前 8 个 float）：
//   p0.rgb = 闪光颜色（默认 1,1,1 白色）
//   p1.x = 闪光强度 0..1（默认 0.8）
layout(set = 2, binding = 0) uniform sampler2D texSampler;
layout(location = 0) in vec2 in_uv;
layout(location = 0) out vec4 fragColor;

layout(set = 3, binding = 0) uniform Params2D {
    vec4 p0;
    vec4 p1;
} params;

void main() {
    vec4 c = texture(texSampler, in_uv);
    float strength = clamp(params.p1.x, 0.0, 1.0);
    fragColor = vec4(mix(c.rgb, params.p0.rgb, strength), c.a);
}
