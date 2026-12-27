#version 450
// MAX_SCENE_LIGHTS 由 CMake 从 engine/src/Config.h 提取后通过 -D 传入（默认兜底 64）
#ifndef MAX_SCENE_LIGHTS
#define MAX_SCENE_LIGHTS 64
#endif
// 3D 贴图 + 多光源 Blinn-Phong 光照（平行光 + 点光距离衰减 + 聚光锥角/衰减，光源来自场景光源组件）。
// 贴图槽位：set=2, binding=0。
// 材质参数（set=3, binding=0，passRecipeMap["frag_params"]）：
//   p0 = RGBA 材质叠色（默认 1,1,1,1）
//   p1.w = 高光锐度 shininess（默认 32）
//   p2.w = 高光强度 specStrength（默认 0.35）
// 场景光源（set=3, binding=1，引擎自动上传）：camPosCount / ambient / lights[MAX_SCENE_LIGHTS]
layout(set = 2, binding = 0) uniform sampler2D texSampler;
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

void main() {
    vec4 texel = texture(texSampler, inUV);
    vec3 albedo = texel.rgb * inColor.rgb * mp.p0.rgb;

    vec3 n = normalize(inNormal);
    if (length(inNormal) < 0.0001) n = vec3(0.0, 1.0, 0.0);
    vec3 viewDir = normalize(sl.camPosCount.xyz - inWorldPos);
    if (dot(n, viewDir) < 0.0) n = -n;

    int count = clamp(int(sl.camPosCount.w + 0.5), 0, 16);
    vec3 colorAcc = albedo * sl.ambient.rgb;
    float shininess = max(mp.p1.w, 1.0);
    float specStrength = max(mp.p2.w, 0.0);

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
        vec3 radiance = L.colInt.rgb * L.colInt.w * atten;
        float ndotl = max(dot(n, toLight), 0.0);
        vec3 h = normalize(toLight + viewDir);
        float spec = pow(max(dot(n, h), 0.0), shininess) * specStrength * step(0.001, ndotl);
        colorAcc += albedo * radiance * ndotl + radiance * spec;
    }
    fragColor = vec4(colorAcc, texel.a * inColor.a * mp.p0.a);
}
