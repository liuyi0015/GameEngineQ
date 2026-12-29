#version 450
// HDR 后处理：亮部邻域泛光、曝光、ACES、饱和度与暗角。
layout(set = 2, binding = 0) uniform sampler2D hdrScene;
layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 fragColor;

layout(set = 3, binding = 0) uniform PostParams {
    vec4 p0; // exposure, bloomThreshold, bloomStrength, bloomRadius
    vec4 p1; // vignette, saturation, 1/width, 1/height
    vec4 p2;
    vec4 p3;
} pp;

vec3 brightPart(vec3 color) {
    float brightness = max(max(color.r, color.g), color.b);
    float contribution = max(brightness - pp.p0.y, 0.0) / max(brightness, 0.0001);
    return color * contribution;
}

vec3 acesFilm(vec3 x) {
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

void main() {
    vec3 scene = texture(hdrScene, inUV).rgb;
    vec2 texel = pp.p1.zw;
    float radius = pp.p0.w;
    vec3 bloom = vec3(0.0);
    // 两圈八方向采样；保持单 Pass 的低成本，同时比简单全屏增亮更有局部光晕。
    for (int i = 0; i < 8; ++i) {
        float angle = float(i) * 0.78539816339;
        vec2 direction = vec2(cos(angle), sin(angle));
        bloom += brightPart(texture(hdrScene, inUV + direction * texel * radius).rgb) * 0.65;
        bloom += brightPart(texture(hdrScene, inUV + direction * texel * radius * 2.5).rgb) * 0.35;
    }
    bloom /= 8.0;
    vec3 hdr = (scene + bloom * pp.p0.z) * pp.p0.x;
    vec3 color = acesFilm(hdr);
    float luminance = dot(color, vec3(0.2126, 0.7152, 0.0722));
    color = mix(vec3(luminance), color, pp.p1.y);
    vec2 centered = (inUV - 0.5) * vec2(1.0, 0.85);
    float vignette = 1.0 - pp.p1.x * smoothstep(0.18, 0.62, length(centered));
    color *= vignette;
    color = pow(max(color, vec3(0.0)), vec3(1.0 / 2.2));
    fragColor = vec4(color, 1.0);
}
