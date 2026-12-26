#version 450
// 2D 灰度化：用于未解锁/禁用按钮置灰或老电影滤镜。
// 片元参数（前 8 个 float）：
//   p0 = 预留
//   p1.x = 灰度混合权重 0..1（默认 1.0；0 原色，1 全灰，支持平滑过渡）
layout(set = 2, binding = 0) uniform sampler2D texSampler;
layout(location = 0) in vec2 in_uv;
layout(location = 0) out vec4 fragColor;

layout(set = 3, binding = 0) uniform Params2D {
    vec4 p0;
    vec4 p1;
} params;

void main() {
    vec4 c = texture(texSampler, in_uv);
    float gray = dot(c.rgb, vec3(0.299, 0.587, 0.114));
    float weight = clamp(params.p1.x, 0.0, 1.0);
    fragColor = vec4(mix(c.rgb, vec3(gray), weight), c.a);
}
