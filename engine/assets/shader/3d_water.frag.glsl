#version 450
// MAX_SCENE_LIGHTS 由 CMake 从 engine/src/Config.h 提取后通过 -D 传入
#ifndef MAX_SCENE_LIGHTS
#define MAX_SCENE_LIGHTS 64
#endif

// 3D 轻量水面（Alpha 混合、不写深度、深度测试仍开启）：适配 Vertex3D（48B）与 3d_tex.vert。
// 用法约定：
// - 水面顶点直接以世界坐标写入（透明管线统一将 model 置单位阵），Transform3DComp 保持默认。
// - 片元采样器 set=2,binding=0 绑“水深图”（passRecipeMap["texture_surface"]）：R 通道存
//   clamp(水深 / depthEncodeRange, 0, 1)，建议配 passRecipeMap["texture_revision"] 显式版本号避免每帧哈希像素。
// - 片元参数 passRecipeMap["frag_params"]（16 个 float）：
//   p0 = 浅水颜色 rgb + 浅水不透明度 w（默认约 0.20,0.52,0.50,0.38）
//   p1 = 深水颜色 rgb + 深水不透明度 w（默认约 0.05,0.26,0.34,0.88）
//   p2 = 雾颜色 rgb + 波纹法线强度 w（0 为镜面静水，默认 1.0）
//   p3 = 雾起始距离 x、雾终止距离 y、动画时间秒 z（CPU 每帧推进）、水深编码满量程米数 w（默认 6.0）
// - 不含水下屏幕折射/体积后处理：水深由水深图提供，河床透过 Alpha 自然显现。

layout(set = 2, binding = 0) uniform sampler2D waterDepthSampler;

layout(location = 0) in vec3 inWorldPos;
layout(location = 1) in vec4 inColor;
layout(location = 2) in vec3 inNormal;
layout(location = 3) in vec2 inUV;
layout(location = 4) in float inViewDepth;
layout(location = 0) out vec4 fragColor;

layout(set = 3, binding = 0) uniform MaterialParams {
    vec4 p0;
    vec4 p1;
    vec4 p2;
    vec4 p3;
} mp;

struct GpuLight {
    vec4 posRange;
    vec4 colInt;
    vec4 dirType;
    vec4 spotCos;
};

layout(set = 3, binding = 1) uniform SceneLights {
    vec4 camPosCount;
    vec4 ambient;
    vec4 reserved0;
    vec4 reserved1;
    GpuLight lights[MAX_SCENE_LIGHTS];
} sl;

float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

// 返回 (value, d/dx, d/dy)，导数精确对应 smoothstep 插值
vec3 valueNoiseDeriv(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    vec2 du = 6.0 * f * (1.0 - f);
    float a = hash21(i);
    float b = hash21(i + vec2(1.0, 0.0));
    float c = hash21(i + vec2(0.0, 1.0));
    float d = hash21(i + vec2(1.0, 1.0));
    float v = mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
    float dx = (b - a) * du.x * (1.0 - u.y) + (d - c) * du.x * u.y;
    float dy = (c - a) * du.y * (1.0 - u.x) + (d - b) * du.y * u.x;
    return vec3(v, dx, dy);
}

// 沿 dir 传播的正弦波斜率贡献（相位速度 speed，米/秒）
vec2 dirWaveSlope(vec2 p, float t, vec2 dir, float wavelength, float speed, float slope) {
    float k = 6.28318530718 / wavelength;
    float phase = k * (dot(dir, p) - speed * t);
    return dir * (slope * cos(phase));
}

void main() {
    vec2 flowDir = normalize(vec2(0.12, 1.0)); // 干流总体自北向南（+Z）微偏东流动

    vec2 texSize = vec2(textureSize(waterDepthSampler, 0));
    vec2 halfTexel = 0.5 / max(texSize, vec2(1.0));
    vec2 uv = clamp(inUV, halfTexel, vec2(1.0) - halfTexel);
    float depthRange = max(mp.p3.w, 0.001);
    float waterDepth = min(texture(waterDepthSampler, uv).r * depthRange, depthRange);

    float time = mp.p3.z;
    float waveStrength = max(mp.p2.w, 0.0);
    float detailFade = 1.0 - smoothstep(60.0, 900.0, inViewDepth); // 远处高频涟漪淡出，防闪烁锯齿

    vec2 p = inWorldPos.xz;
    vec2 grad = vec2(0.0);
    grad += dirWaveSlope(p, time, normalize(vec2(0.12, 1.0)), 19.0, 1.65, 0.050);
    grad += dirWaveSlope(p, time, normalize(vec2(0.45, 0.89)), 11.3, 1.30, 0.052);
    grad += dirWaveSlope(p, time, normalize(vec2(-0.62, 0.78)), 7.1, 1.10, 0.048);

    vec2 fineGrad = vec2(0.0);
    fineGrad += dirWaveSlope(p, time, normalize(vec2(0.88, -0.47)), 4.3, 0.92, 0.040);
    fineGrad += dirWaveSlope(p, time, normalize(vec2(-0.85, -0.52)), 2.7, 0.78, 0.034);
    fineGrad += dirWaveSlope(p, time, normalize(vec2(0.32, -0.95)), 1.65, 0.64, 0.026);

    // 顺流平流的不规则细涟漪，打破正弦波规则感
    vec2 advected = p - flowDir * (time * 1.35);
    vec3 n1 = valueNoiseDeriv(advected * 0.85);
    vec3 n2 = valueNoiseDeriv(advected * 2.3 + vec2(17.3, 5.1));
    fineGrad += n1.yz * 0.038 + n2.yz * 0.018;
    grad += fineGrad * detailFade;

    vec3 N = normalize(vec3(-grad.x * waveStrength, 1.0, -grad.y * waveStrength));
    vec3 toCam = sl.camPosCount.xyz - inWorldPos;
    float camDist = length(toCam);
    vec3 V = camDist > 0.0001 ? (toCam / camDist) : vec3(0.0, 1.0, 0.0);
    if (dot(N, V) < 0.0) N = -N;

    // 多光源：水体内部受光偏顶光，高光用扰动法线出太阳碎金与柔和光泽
    vec3 bodyLight = sl.ambient.rgb + vec3(0.12, 0.14, 0.16);
    vec3 specSum = vec3(0.0);
    int count = clamp(int(sl.camPosCount.w + 0.5), 0, MAX_SCENE_LIGHTS);
    for (int i = 0; i < MAX_SCENE_LIGHTS; ++i) {
        if (i >= count) break;
        GpuLight L = sl.lights[i];
        int type = int(L.dirType.w + 0.5);
        vec3 toLight;
        float atten = 1.0;
        if (type == 0) {
            toLight = normalize(-L.dirType.xyz);
        } else {
            vec3 delta = L.posRange.xyz - inWorldPos;
            float dist = length(delta);
            if (dist > L.posRange.w) continue;
            toLight = delta / max(dist, 0.0001);
            float r = dist / max(L.posRange.w, 0.0001);
            atten = max(0.0, 1.0 - r * r);
            atten *= atten;
            if (type == 2) {
                float cosAngle = dot(normalize(L.dirType.xyz), -toLight);
                float spot = clamp((cosAngle - L.spotCos.y) / max(L.spotCos.x - L.spotCos.y, 0.0001), 0.0, 1.0);
                atten *= spot * spot;
            }
        }
        float topDiffuse = max(toLight.y, 0.12);
        bodyLight += L.colInt.rgb * L.colInt.w * topDiffuse * atten * 0.45;
        float ndotl = max(dot(N, toLight), 0.0);
        if (ndotl > 0.001) {
            vec3 H = normalize(toLight + V);
            float ndh = max(dot(N, H), 0.0);
            float localSpec = pow(ndh, 240.0) * 2.2 + pow(ndh, 36.0) * 0.14;
            float localWeight = type == 0 ? 1.0 : 0.35; // 点/聚光在河面上只留弱反光，避免假太阳斑
            specSum += L.colInt.rgb * L.colInt.w * localSpec * atten * localWeight;
        }
    }

    // 水深吸收近似（Beer-Lambert 风格）：浅处透河沙，深处呈浓郁青蓝
    float absorb = 1.0 - exp(-waterDepth * 0.38);
    vec3 bodyAlbedo = mix(mp.p0.rgb, mp.p1.rgb, absorb) * inColor.rgb;

    // 顺流拉长并向下游漂移的水纹条带，让河面有“在流”的读感
    vec2 flowPerp = vec2(-flowDir.y, flowDir.x);
    vec2 streamCoord = vec2(dot(p, flowPerp) * 0.24, dot(p, flowDir) * 0.065 - time * 0.24);
    float streamNoise = valueNoiseDeriv(streamCoord).x;
    bodyAlbedo *= 0.94 + 0.12 * streamNoise;

    vec3 R = reflect(-V, N);
    vec3 horizonSky = mix(mp.p2.rgb, vec3(0.95, 0.97, 1.0), 0.18);
    vec3 zenithSky = mp.p2.rgb * vec3(0.46, 0.66, 1.06);
    vec3 skyRefl = mix(horizonSky, zenithSky, smoothstep(0.0, 0.7, max(R.y, 0.0))) * 0.90;

    float ndv = clamp(dot(N, V), 0.0, 1.0);
    float fresnel = 0.02 + 0.98 * pow(1.0 - ndv, 5.0);
    vec3 col = mix(bodyAlbedo * bodyLight, skyRefl, clamp(fresnel, 0.0, 0.88));

    // 岸边薄泡沫：断续水舌轻拍岸滩，不做整圈死板白边
    float shoreBand = (1.0 - smoothstep(0.10, 1.15, waterDepth)) * smoothstep(0.0, 0.14, waterDepth);
    float lap = 0.5 + 0.5 * sin(waterDepth * 13.0 - time * 2.4 + streamNoise * 5.0);
    float foam = shoreBand * smoothstep(0.38, 0.72, lap * 0.65 + streamNoise * 0.55) * 0.62;
    vec3 foamCol = vec3(0.88, 0.93, 0.95) * min(bodyLight, vec3(1.15));
    col = mix(col, foamCol, foam);

    float alpha = mix(mp.p0.w, mp.p1.w, absorb) + fresnel * 0.32;
    alpha = mix(alpha, 0.94, clamp(foam * 1.5, 0.0, 1.0));
    alpha = clamp(alpha + min(dot(specSum, vec3(0.3333)), 1.0) * 0.55, 0.0, 0.98);
    // 水深接近 0 时不透明度平滑归零，消除抬升水面与岸坡交界硬边
    alpha *= smoothstep(0.0, 0.48, waterDepth);

    col += specSum;

    float start = max(mp.p3.x, 0.0);
    float end = max(mp.p3.y, start + 0.001);
    float fogFactor = clamp((inViewDepth - start) / (end - start), 0.0, 1.0);
    col = mix(col, mp.p2.rgb, fogFactor); // 与地形同一雾公式：远处水底已被雾染成同色，叠合后自然融进地平线

    fragColor = vec4(col, alpha);
}
