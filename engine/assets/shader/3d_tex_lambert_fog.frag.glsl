#version 450
// MAX_SCENE_LIGHTS 由 CMake 从 engine/src/Config.h 提取后通过 -D 传入（默认兜底 64）
#ifndef MAX_SCENE_LIGHTS
#define MAX_SCENE_LIGHTS 64
#endif
// 3D 贴图 + 多光源 Lambert 漫反射 + 线性距离雾（适合开放世界/大地图建筑与街景，远景在卸载前柔和融进雾色）。
// 贴图槽位：set=2, binding=0（surface 传 nullptr 时 Render3DPass 自动用内置 1x1 白图，纯靠顶点色染色）。
// 材质参数：set=3, binding=0（passRecipeMap["frag_params"]，共 16 个 float）：
//   p0 = RGBA 材质叠色（默认 1,1,1,1）
//   p2.rgb = 雾颜色（默认 0.93, 0.66, 0.50）
//   p3.x = 雾起始距离（默认 65.0），p3.y = 雾完全遮蔽距离（默认 185.0）
// 场景光源：set=3, binding=1（引擎自动收集离相机最近优先的最多 16 盏灯）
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
    vec4 posRange;   // xyz 世界位置, w range
    vec4 colInt;     // rgb 颜色, w 强度
    vec4 dirType;    // xyz 光线传播方向, w 类型(0=平行,1=点,2=聚光)
    vec4 spotCos;    // x cos(inner), y cos(outer)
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
    if (dot(n, viewDir) < 0.0) n = -n; // 双面光照修正

    int count = clamp(int(sl.camPosCount.w + 0.5), 0, 16);
    vec3 diffuseLight = sl.ambient.rgb;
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
        float ndotl = max(dot(n, toLight), 0.0);
        diffuseLight += L.colInt.rgb * L.colInt.w * ndotl * atten;
    }
    vec3 lit = albedo * diffuseLight;
    float start = max(mp.p3.x, 0.0);
    float end = max(mp.p3.y, start + 0.001);
    float fogFactor = clamp((inViewDepth - start) / (end - start), 0.0, 1.0);
    fragColor = vec4(mix(lit, mp.p2.rgb, fogFactor), texel.a * inColor.a * mp.p0.a);
}
