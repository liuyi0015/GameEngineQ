#include "CityApplication.h"
#include "Config.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <iostream>
#include <stdexcept>

#include <SDL3/SDL.h>
#include <SDL3/SDL_pixels.h>
#include <SDL3_ttf/SDL_ttf.h>

#include "ChunkMeshBuilder.h"
#include "MeshBuilder.h"
#include "MeshAsset.h"
#include "CityAssetDatabase.h"
#include "PrefabRuntime.h"
#include "DevTool.h"
#include "ModelLoader.h"
#include "Physics3DComponents.h"
#include "Physics3DSystem.h"
#include "Particle3DSystem.h"
#include "core/Context.hpp"
#include "core/AudioPlayer.h"
#include "core/SurfaceLoader.h"
#include "ecs/BaseComponents.h"
#include "ecs/Util.h"
#include "ecs/comps/LightComponents.h"
#include "ecs/comps/TextComponents.h"
#include "ecs/systems/render-chain/SdlGpuRenderSystem.h"
#include "ecs/systems/render-chain/TextLabelSystem.h"
#include "ecs/util/Entity2DUtil.h"
#include "ecs/util/TransformSceneUtil.h"
#include "input/InputState.h"

namespace {
    // 数值统一在 src/Config.h（citycfg）修改，这里只做本地别名保持下文可读
    constexpr const char* FONT_PATH = citycfg::FONT_PATH;
    constexpr uint32_t WORLD_SEED = citycfg::WORLD_SEED;
    constexpr float PI_F = 3.14159265358979323846f;
    constexpr glm::vec3 FOG_COLOR(citycfg::FOG_COLOR_R, citycfg::FOG_COLOR_G, citycfg::FOG_COLOR_B);
    constexpr float FOG_START = citycfg::FOG_START;
    constexpr float FOG_END = citycfg::FOG_END;
    constexpr float TOWN_BOUND = citycfg::TOWN_BOUND;
    constexpr float INTERIOR_DRAW_DIST = citycfg::INTERIOR_DRAW_DIST;
    constexpr int LIGHT_POOL_COUNT = citycfg::LIGHT_POOL_COUNT;
    constexpr int MINIMAP_POOL_SIZE = citycfg::MINIMAP_POOL_SIZE;

    SDL_Color C(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) { return SDL_Color{r, g, b, a}; }

    void fillRect(SDL_Surface* surf, int x, int y, int w, int h, Uint32 rgba) {
        const SDL_Rect r{x, y, w, h};
        SDL_FillSurfaceRect(surf, &r, rgba);
    }

    Material makeHudMaterialLocal(SDL_Surface* surf) {
        Material m;
        m.passRecipeMap["shader_pipeline"] = std::string("texture");
        m.passRecipeMap["2dprocess"] = SoftRecipe{"2dprocess", {255, 255, 255, 255}, surf};
        return m;
    }
    float approxTextWidth(const std::string& text, int fontSize) {
        float w = 0.0f;
        const float s = static_cast<float>(fontSize);
        for (size_t i = 0; i < text.size();) {
            const unsigned char b = static_cast<unsigned char>(text[i]);
            if (b < 0x80) { w += s * 0.55f; ++i; }
            else if ((b & 0xE0) == 0xC0) { w += s * 0.60f; i += 2; }
            else if ((b & 0xF0) == 0xE0) { w += s; i += 3; }
            else { w += s; i += 4; }
        }
        return w;
    }

    std::string relativeDirectionLabel(float actorYawDeg, float dx, float dz) {
        const float targetYaw = std::atan2(-dx, -dz) * 180.0f / PI_F;
        float rel = targetYaw - actorYawDeg;
        while (rel > 180.0f) rel -= 360.0f;
        while (rel < -180.0f) rel += 360.0f;
        const float a = std::fabs(rel);
        if (a >= 160.0f) return "正后方";
        if (a < 22.0f) return "正前方";
        if (rel < 0.0f) {
            if (a < 65.0f) return "右前方";
            if (a < 118.0f) return "右侧";
            return "右后方";
        }
        if (a < 65.0f) return "左前方";
        if (a < 118.0f) return "左侧";
        return "左后方";
    }

    float wrapDeg(float a) {
        while (a > 180.0f) a -= 360.0f;
        while (a < -180.0f) a += 360.0f;
        return a;
    }
}

CityApplication::CityApplication() = default;

CityApplication::~CityApplication() {
    // 先显式收尾资产工作线程，再释放 ECS/GPU；后台任务只持有路径字符串，不访问本类实体。
    cityAssets_.shutdownStreaming();
    // 音频设备/互斥锁必须在 SDL_Quit 之前释放（SDL_AppQuit 会先 delete 本类再 SDL_Quit）
    AudioPlayer::shutdown();
    if (window_ != nullptr) {
        SDL_SetWindowRelativeMouseMode(window_, false);
    }
    // 手动释放：先释放 DevTool 回调（可能访问本类成员），再析构预制体运行时与 Scene，最后释放源贴图
    devTool_.reset();
    prefabRuntime_.reset();
    scene_.reset();
    ownedSystems_.clear();
    for (SDL_Surface* s : ownedSurfaces_) {
        if (s != nullptr) SDL_DestroySurface(s);
    }
    ownedSurfaces_.clear();
}

SDL_Surface* CityApplication::trackSurface(SDL_Surface* s) {
    if (s == nullptr) throw std::runtime_error("创建 SDL_Surface 失败");
    ownedSurfaces_.push_back(s);
    return s;
}

SDL_Surface* CityApplication::makeSolidSurface(SDL_Color c) {
    SDL_Surface* s = SDL_CreateSurface(1, 1, SDL_PIXELFORMAT_RGBA32);
    if (s == nullptr) throw std::runtime_error("创建 1x1 颜色贴图失败");
    SDL_FillSurfaceRect(s, nullptr, SDL_MapSurfaceRGBA(s, c.r, c.g, c.b, c.a));
    return trackSurface(s);
}

SDL_Surface* CityApplication::createAsphaltSurface() {
    SDL_Surface* s = SDL_CreateSurface(128, 128, SDL_PIXELFORMAT_RGBA32);
    if (!s) throw std::runtime_error("创建沥青贴图失败");
    Uint32 rLut[256], gLut[256], bLut[256];
    for (int i = 0; i < 256; ++i) {
        rLut[i] = SDL_MapSurfaceRGBA(s, static_cast<Uint8>(i), 0, 0, 0);
        gLut[i] = SDL_MapSurfaceRGBA(s, 0, static_cast<Uint8>(i), 0, 0);
        bLut[i] = SDL_MapSurfaceRGBA(s, 0, 0, static_cast<Uint8>(i), 0);
    }
    const Uint32 aBits = SDL_MapSurfaceRGBA(s, 0, 0, 0, 255);
    const int stride = static_cast<int>(s->pitch / 4);
    Uint32* pixels = static_cast<Uint32*>(s->pixels);
    for (int y = 0; y < 128; ++y) {
        Uint32* row = pixels + y * stride;
        for (int x = 0; x < 128; ++x) {
            uint32_t h = static_cast<uint32_t>(x * 374761393u + y * 668265263u);
            h = (h ^ (h >> 13)) * 1274126177u;
            const int n = static_cast<int>((h >> 24) & 0x1F) - 16;
            const int v = std::clamp(78 + n, 54, 104);
            row[x] = rLut[v] | gLut[v + 1] | bLut[v + 3] | aBits;
        }
    }
    return trackSurface(s);
}

SDL_Surface* CityApplication::createSidewalkSurface() {
    SDL_Surface* s = SDL_CreateSurface(128, 128, SDL_PIXELFORMAT_RGBA32);
    if (!s) throw std::runtime_error("创建人行道贴图失败");
    Uint32 rLut[256], gLut[256], bLut[256];
    for (int i = 0; i < 256; ++i) {
        rLut[i] = SDL_MapSurfaceRGBA(s, static_cast<Uint8>(i), 0, 0, 0);
        gLut[i] = SDL_MapSurfaceRGBA(s, 0, static_cast<Uint8>(i), 0, 0);
        bLut[i] = SDL_MapSurfaceRGBA(s, 0, 0, static_cast<Uint8>(i), 0);
    }
    const Uint32 aBits = SDL_MapSurfaceRGBA(s, 0, 0, 0, 255);
    const int stride = static_cast<int>(s->pitch / 4);
    Uint32* pixels = static_cast<Uint32*>(s->pixels);
    for (int y = 0; y < 128; ++y) {
        Uint32* row = pixels + y * stride;
        for (int x = 0; x < 128; ++x) {
            const int base = (x % 64 == 0) || (y % 64 == 0) ? 138 : 168;
            row[x] = rLut[base] | gLut[base - 2] | bLut[base - 8] | aBits;
        }
    }
    return trackSurface(s);
}

SDL_Surface* CityApplication::createPlasterSurface() {
    // 明亮中性的细微颗粒素色贴图：乘顶点色后保留墙面/家具/标线颜色，并提供轻微表面质感
    SDL_Surface* s = SDL_CreateSurface(64, 64, SDL_PIXELFORMAT_RGBA32);
    if (!s) throw std::runtime_error("创建墙面素色贴图失败");
    Uint32 cLut[256];
    for (int i = 0; i < 256; ++i) cLut[i] = SDL_MapSurfaceRGBA(s, static_cast<Uint8>(i), static_cast<Uint8>(i), static_cast<Uint8>(i), 255);
    const int stride = static_cast<int>(s->pitch / 4);
    Uint32* pixels = static_cast<Uint32*>(s->pixels);
    for (int y = 0; y < 64; ++y) {
        Uint32* row = pixels + y * stride;
        for (int x = 0; x < 64; ++x) {
            uint32_t h = static_cast<uint32_t>(x * 2246822519u + y * 3266489917u);
            h ^= h >> 15;
            row[x] = cLut[247 + (h % 9)]; // 极低对比细颗粒，避免 64x64 纹理平铺后出现双值色块
        }
    }
    return trackSurface(s);
}

SDL_Surface* CityApplication::createSkySurface() {
    // 1024×2048 晚霞天空图：按世界高度折算回原 540m 梯度坐标，保证远山/落日仰角不变且高处纯色天顶无缝延伸到 y=1900
    constexpr int W = 1024, H = 2048;
    SDL_Surface* s = SDL_CreateSurface(W, H, SDL_PIXELFORMAT_RGBA32);
    if (!s) throw std::runtime_error("创建天空渐变贴图失败");
    struct Stop { float pos; glm::vec3 col; };
    constexpr float skyYTop = 1900.0f, skyYBot = -80.0f;
    constexpr float vHorizon = skyYTop / (skyYTop - skyYBot);
    const Stop stops[5] = {
        {0.00f, {42, 66, 124}},
        {0.32f, {118, 108, 164}},
        {0.60f, {216, 142, 138}},
        {0.78f, {246, 174, 122}},
        {vHorizon, {237, 168, 128}}
    };
    const glm::vec3 fogExact(237.0f, 168.0f, 128.0f);
    Uint32* pixels = static_cast<Uint32*>(s->pixels);
    const int stride = static_cast<int>(s->pitch / 4);
    Uint32 rLut[256], gLut[256], bLut[256];
    for (int i = 0; i < 256; ++i) {
        rLut[i] = SDL_MapSurfaceRGBA(s, static_cast<Uint8>(i), 0, 0, 0);
        gLut[i] = SDL_MapSurfaceRGBA(s, 0, static_cast<Uint8>(i), 0, 0);
        bLut[i] = SDL_MapSurfaceRGBA(s, 0, 0, static_cast<Uint8>(i), 0);
    }
    const Uint32 aBits = SDL_MapSurfaceRGBA(s, 0, 0, 0, 255);

    struct CloudSpec { float uc, vc, hw, hh; glm::vec3 col; float strength; };
    const CloudSpec clouds[6] = {
        {0.08f, 0.45f, 0.055f, 0.016f, {255, 202, 178}, 0.55f},
        {0.21f, 0.62f, 0.070f, 0.013f, {250, 188, 160}, 0.50f},
        {0.36f, 0.36f, 0.060f, 0.015f, {218, 172, 186}, 0.45f},
        {0.58f, 0.56f, 0.085f, 0.018f, {255, 204, 166}, 0.58f},
        {0.77f, 0.41f, 0.050f, 0.012f, {224, 178, 186}, 0.42f},
        {0.90f, 0.68f, 0.075f, 0.013f, {255, 198, 158}, 0.52f}
    };
    // 1D 高斯因子可分离：exp(-dx²-hy²) = exp(-dx²)*exp(-hy²)，预先按列/按行各算 1024+2048 次即可
    std::vector<float> cloudX[6];
    std::vector<float> sunX(W);
    std::vector<float> ridgeFarX(W), ridgeNearX(W);
    for (int c = 0; c < 6; ++c) {
        cloudX[c].resize(W);
        const auto& cs = clouds[c];
        for (int x = 0; x < W; ++x) {
            float du = std::fabs(static_cast<float>(x) / W - cs.uc);
            if (du > 0.5f) du = 1.0f - du;
            cloudX[c][x] = std::exp(-(du * du) / (cs.hw * cs.hw));
        }
    }
    for (int x = 0; x < W; ++x) {
        const float u = static_cast<float>(x) / static_cast<float>(W);
        const float uu = u * 6.2831853f;
        float du = std::fabs(u - 0.145f);
        if (du > 0.5f) du = 1.0f - du;
        const float dx = du / 0.034f;
        sunX[x] = dx * dx; // 存 x 方向平方项，行内加 y 项得 r²
        ridgeFarX[x] = 0.828f - (0.012f * std::sin(uu * 5.0f + 0.4f) + 0.008f * std::sin(uu * 11.0f + 1.7f) + 0.004f * std::sin(uu * 23.0f));
        ridgeNearX[x] = 0.838f - (0.007f * std::sin(uu * 7.0f + 2.2f) + 0.005f * std::sin(uu * 17.0f + 0.8f));
    }

    for (int y = 0; y < H; ++y) {
        const float vRaw = static_cast<float>(y) / static_cast<float>(H - 1);
        const float worldY = skyYTop - vRaw * (skyYTop - skyYBot);
        const float v = 0.85185f - worldY / 540.0f;
        Uint32* row = pixels + y * stride;
        if (v >= vHorizon) {
            for (int x = 0; x < W; ++x) row[x] = rLut[237] | gLut[168] | bLut[128] | aBits;
            continue;
        }
        glm::vec3 rowBase = (v <= 0.0f) ? stops[0].col : stops[4].col;
        for (int i = 0; i < 4; ++i) {
            if (v >= stops[i].pos && v <= stops[i + 1].pos) {
                const float t = (v - stops[i].pos) / (stops[i + 1].pos - stops[i].pos);
                rowBase = stops[i].col * (1.0f - t) + stops[i + 1].col * t;
                break;
            }
        }
        float cloudY[6];
        for (int c = 0; c < 6; ++c) {
            const float dy = (v - clouds[c].vc) / clouds[c].hh;
            cloudY[c] = std::exp(-(dy * dy)) * clouds[c].strength;
        }
        const float sunDy = (v - 0.775f) / 0.036f;
        const float sunY2 = sunDy * sunDy;
        const float baseR = rowBase.x, baseG = rowBase.y, baseB = rowBase.z;
        for (int x = 0; x < W; ++x) {
            float rr = baseR, gg = baseG, bb = baseB;
            for (int c = 0; c < 6; ++c) {
                const float w = cloudX[c][x] * cloudY[c];
                const float iw = 1.0f - w;
                rr = rr * iw + clouds[c].col.x * w;
                gg = gg * iw + clouds[c].col.y * w;
                bb = bb * iw + clouds[c].col.z * w;
            }
            const float r2 = sunX[x] + sunY2;
            if (r2 < 1.0f) {
                const float t = std::sqrt(r2);
                rr = 255.0f * (1.0f - t) + 255.0f * t;
                gg = 238.0f * (1.0f - t) + 206.0f * t;
                bb = 188.0f * (1.0f - t) + 130.0f * t;
            } else if (r2 < 4.5f) {
                const float glow = std::exp(-(r2 - 1.0f) * 1.4f) * 0.42f;
                const float ig = 1.0f - glow;
                rr = rr * ig + 255.0f * glow;
                gg = gg * ig + 214.0f * glow;
                bb = bb * ig + 150.0f * glow;
            }
            if (v >= ridgeFarX[x]) {
                const float t = (v - ridgeFarX[x]) / (vHorizon - ridgeFarX[x]) * 0.75f;
                const float it = 1.0f - t;
                rr = 178.0f * it + fogExact.x * t;
                gg = 132.0f * it + fogExact.y * t;
                bb = 148.0f * it + fogExact.z * t;
            }
            if (v >= ridgeNearX[x]) {
                const float t = (v - ridgeNearX[x]) / (vHorizon - ridgeNearX[x]) * 0.8f;
                const float it = 1.0f - t;
                rr = 156.0f * it + fogExact.x * t;
                gg = 116.0f * it + fogExact.y * t;
                bb = 134.0f * it + fogExact.z * t;
            }
            const int ri = static_cast<int>(std::clamp(rr, 0.0f, 255.0f));
            const int gi = static_cast<int>(std::clamp(gg, 0.0f, 255.0f));
            const int bi = static_cast<int>(std::clamp(bb, 0.0f, 255.0f));
            row[x] = rLut[ri] | gLut[gi] | bLut[bi] | aBits;
        }
    }
    return trackSurface(s);
}

Material CityApplication::makeFogLitMaterial(SDL_Surface* surface) {
    Material m;
    m.passRecipeMap["shader_pipeline"] = std::string("3d_tex_lambert_fog");
    m.passRecipeMap["3dprocess"] = SoftRecipe{"3d_tex_lambert_fog", {255, 255, 255, 255}, surface};
    m.passRecipeMap["texture_revision"] = uint64_t(1); // 贴图内容创建后不变，免每帧像素哈希
    std::array<float, 16> p{};
    p[0] = 1.0f; p[1] = 1.0f; p[2] = 1.0f; p[3] = 1.0f;
    p[8] = FOG_COLOR.x; p[9] = FOG_COLOR.y; p[10] = FOG_COLOR.z;
    p[12] = FOG_START; p[13] = FOG_END;
    m.passRecipeMap["frag_params"] = p;
    return m;
}

Material CityApplication::makeUnlitMaterial(SDL_Surface* surface) {
    Material m;
    m.passRecipeMap["shader_pipeline"] = std::string("3d_tex_unlit");
    m.passRecipeMap["3dprocess"] = SoftRecipe{"3d_tex_unlit", {255, 255, 255, 255}, surface};
    m.passRecipeMap["texture_revision"] = uint64_t(1);
    std::array<float, 16> p{};
    p[0] = 1.0f; p[1] = 1.0f; p[2] = 1.0f; p[3] = 1.0f;
    m.passRecipeMap["frag_params"] = p;
    return m;
}

Entity CityApplication::addStaticMesh(Mesh mesh, const Material& mat, const glm::vec3& pos) {
    const Entity e = ecs::createEntity(scene_.get());
    ecs::setComponent<ecs::Enabled>(scene_.get(), e, ecs::Enabled{true});
    ecs::setComponent<Transform3DComp>(scene_.get(), e,
        Transform3DComp{{{pos.x, pos.y, pos.z}, {0, 0, 0}, {1, 1, 1}}});
    ecs::setComponent<Drawable3DFlag>(scene_.get(), e, Drawable3DFlag{mat, std::move(mesh)});
    return e;
}

Entity CityApplication::addHudRect(float leftPx, float topPx, float w, float h, SDL_Color color, int zOrder) {
    SDL_Surface* s = makeSolidSurface(color);
    const Entity e = ecs::createEntity(scene_.get());
    ecs::setComponent<ecs::Enabled>(scene_.get(), e, ecs::Enabled{true});
    const glm::vec2 center = hudWorldPos(leftPx + w * 0.5f, topPx + h * 0.5f);
    ecs::setComponent<Transform2DComp>(scene_.get(), e,
        Transform2DComp{Transform2D{center, 0.0f, glm::vec2(w, h)}, nullptr});
    ecs::setComponent<Drawable2DFlag>(scene_.get(), e, Drawable2DFlag{zOrder, makeHudMaterialLocal(s), Mesh{}});
    return e;
}

Entity CityApplication::addHudLabel(const std::string& text, float centerPxX, float centerPxY, int fontSize, SDL_Color color, int zOrder) {
    const Entity e = ecs::createEntity(scene_.get());
    ecs::setComponent<ecs::Enabled>(scene_.get(), e, ecs::Enabled{true});
    ecs::setComponent<Transform2DComp>(scene_.get(), e,
        Transform2DComp{Transform2D{hudWorldPos(centerPxX, centerPxY), 0.0f, glm::vec2(1.0f, 1.0f)}, nullptr});
    ecs::setComponent<TextLabelComp>(scene_.get(), e, TextLabelComp{text, FONT_PATH, fontSize, color, zOrder});
    return e;
}

void CityApplication::init() {
    const Uint64 initT0 = SDL_GetTicks();
    SDL_SetWindowTitle(window_, "无人街区 · CityBlock（正在加载夕坂资产…）");
    Uint64 initLast = initT0;
    auto stage = [&](const char* name) {
        const Uint64 now = SDL_GetTicks();
        std::printf("[CityBlock][Init] %-28s +%llu ms (累计 %llu ms)\n", name,
                    static_cast<unsigned long long>(now - initLast),
                    static_cast<unsigned long long>(now - initT0));
        std::fflush(stdout);
        SDL_PumpEvents();
        initLast = now;
    };
    window_ = ApplicationContext::getInstance().get<SDL_Window*>("window");
    carGroundY_ = city::ROAD_Y;

    SDL_Surface* asphaltTex = createAsphaltSurface();
    SDL_Surface* sidewalkTex = createSidewalkSurface();
    SDL_Surface* plasterTex = createPlasterSurface();
    SDL_Surface* skyTex = createSkySurface();

    roadMat_ = makeFogLitMaterial(asphaltTex);
    walkMat_ = makeFogLitMaterial(sidewalkTex);
    trimMat_ = makeFogLitMaterial(plasterTex);
    interiorMat_ = makeFogLitMaterial(plasterTex);
    if (auto it = interiorMat_.passRecipeMap.find("frag_params"); it != interiorMat_.passRecipeMap.end()) {
        // 室内墙面使用较低反照率，避免局部点光与残余方向光叠加后过曝、裁掉蓝通道而发黄绿。
        if (auto* p = std::any_cast<std::array<float, 16>>(&it->second)) {
            (*p)[0] = 0.34f; (*p)[1] = 0.33f; (*p)[2] = 0.32f;
        }
    }
    // 预制体家具材质：纯白无贴图让零件顶点色干净呈现；反照率与室内墙面一致(0.56)，避免穿顶阳光+点光叠加过曝
    interiorPropMat_ = makeFogLitMaterial(nullptr);
    if (auto it = interiorPropMat_.passRecipeMap.find("frag_params"); it != interiorPropMat_.passRecipeMap.end()) {
        if (auto* p = std::any_cast<std::array<float, 16>>(&it->second)) { (*p)[0] = 0.48f; (*p)[1] = 0.47f; (*p)[2] = 0.45f; }
    }
    unlitMat_ = makeUnlitMaterial(nullptr);
    AudioPlayer::init();
    stage("procedural textures & mats");

    // 1) 系统与显式顺序：物理 fixed_update=20，文本 update=10，渲染 draw=100
    auto renderSys = std::make_unique<SdlGpuRenderSystem>();
    auto textSys = std::make_unique<TextLabelSystem>();
    auto physSys = std::make_unique<Physics3DSystem>();
    auto particleSys = std::make_unique<Particle3DSystem>();
    renderSystem_ = renderSys.get();
    textSystem_ = textSys.get();
    physics_ = physSys.get();
    particleSystem_ = particleSys.get();
    ownedSystems_.push_back(std::move(renderSys));
    ownedSystems_.push_back(std::move(textSys));
    ownedSystems_.push_back(std::move(physSys));
    ownedSystems_.push_back(std::move(particleSys));

    scene_ = std::make_unique<ecs::Scene>();
    prefabRuntime_ = std::make_unique<PrefabRuntime>(scene_.get(), interiorPropMat_, unlitMat_, physics_);
    ecs::ExecutionOrders physOrd;
    physOrd.fixed_update_order = 20;
    ecs::addSystem(scene_.get(), physics_, physOrd);
    ecs::ExecutionOrders textOrd;
    textOrd.update_order = 10;
    ecs::addSystem(scene_.get(), textSystem_, textOrd);
    ecs::ExecutionOrders particleOrd;
    particleOrd.update_order = 20;
    ecs::addSystem(scene_.get(), particleSystem_, particleOrd);
    ecs::ExecutionOrders drawOrd;
    drawOrd.draw_order = 100;
    ecs::addSystem(scene_.get(), renderSystem_, drawOrd);

    // 可复用的交互火花发射器：每次成功交互只改变发射原点并 burst，不为每颗粒子创建实体。
    interactionParticleEmitter_ = ecs::createEntity(scene_.get());
    ecs::setComponent<ecs::Enabled>(scene_.get(), interactionParticleEmitter_, ecs::Enabled{true});
    ecs::setComponent<Transform3DComp>(scene_.get(), interactionParticleEmitter_, Transform3DComp{});
    Particle3DEmitterComp interactionFx;
    interactionFx.capacity = 96;
    interactionFx.seed = 20261228u;
    interactionFx.emissionRate = 0.0f;
    interactionFx.lifetimeMin = 0.65f;
    interactionFx.lifetimeMax = 1.10f;
    interactionFx.velocityMin = {-1.1f, 0.7f, -1.1f};
    interactionFx.velocityMax = {1.1f, 2.0f, 1.1f};
    interactionFx.sizeStart = 0.16f;
    interactionFx.sizeEnd = 0.04f;
    ecs::setComponent<Particle3DEmitterComp>(scene_.get(), interactionParticleEmitter_, interactionFx);
    Drawable3DFlag particleDrawable;
    particleDrawable.material = unlitMat_;
    ecs::setComponent<Drawable3DFlag>(scene_.get(), interactionParticleEmitter_, particleDrawable);

    // 2) 光照：黄昏暖阳主平行光 + 冷蓝补光；室内灯光由动态点光源池按最近房间分配
    {
        const Entity sun = ecs::createEntity(scene_.get());
        ecs::setComponent<ecs::Enabled>(scene_.get(), sun, ecs::Enabled{true});
        DirectionalLightComp d{};
        d.direction = {-0.52f, -0.66f, -0.42f};
        d.color = {1.0f, 0.88f, 0.74f};
        d.intensity = 1.05f;
        ecs::setComponent<DirectionalLightComp>(scene_.get(), sun, d);

        const Entity fill = ecs::createEntity(scene_.get());
        ecs::setComponent<ecs::Enabled>(scene_.get(), fill, ecs::Enabled{true});
        DirectionalLightComp f{};
        f.direction = {0.6f, -0.48f, 0.5f};
        f.color = {0.62f, 0.74f, 1.0f};
        f.intensity = 0.46f;
        ecs::setComponent<DirectionalLightComp>(scene_.get(), fill, f);

        for (int i = 0; i < LIGHT_POOL_COUNT; ++i) {
            const Entity le = ecs::createEntity(scene_.get());
            ecs::setComponent<ecs::Enabled>(scene_.get(), le, ecs::Enabled{false});
            ecs::setComponent<Transform3DComp>(scene_.get(), le, Transform3DComp{{{0, -50.0f, 0}, {0, 0, 0}, {1, 1, 1}}});
            PointLightComp pl{};
            pl.color = {1.0f, 0.86f, 0.66f};
            pl.intensity = 0.85f;
            pl.range = 8.2f;
            ecs::setComponent<PointLightComp>(scene_.get(), le, pl);
            lightPoolEntities_.push_back(le);
        }
    }

    // 3) 玩家小车（初始在 x=0 大道东侧右行车道，朝 -Z 直行）
    {
        Mesh carBody, carLights;
        buildPlayerCarMeshes(carBody, carLights);
        car_.x = 4.5f; car_.z = 24.0f; car_.yawDeg = 0.0f; car_.speed = 0.0f;
        Material bodyMat = makeFogLitMaterial(nullptr);
        carEntity_ = addStaticMesh(carBody, bodyMat, {car_.x, 0.01f, car_.z});
        carLightsEntity_ = ecs::createEntity(scene_.get());
        ecs::setComponent<ecs::Enabled>(scene_.get(), carLightsEntity_, ecs::Enabled{true});
        Transform3DComp childTc{Transform3D{glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(1.0f)}, carEntity_};
        ecs::setComponent<Transform3DComp>(scene_.get(), carLightsEntity_, childTc);
        ecs::setComponent<Drawable3DFlag>(scene_.get(), carLightsEntity_,
            Drawable3DFlag{makeUnlitMaterial(nullptr), carLights});
    }

    // 4) 天空穹四面墙（跟随相机 XZ 平移；yTop=1900 让抬头看钟楼尖顶也不会露出墙上沿清屏色，地平线仍在 y=0）
    {
        const float S = 560.0f, yTop = 1900.0f, yBot = -80.0f;
        MeshBuilder sky;
        const glm::vec4 white(1, 1, 1, 1);
        sky.addQuad({-S, yTop, -S}, {-S, yTop, S}, {-S, yBot, S}, {-S, yBot, -S}, {1, 0, 0}, white, 1.0f, 1.0f);
        sky.addQuad({S, yTop, S}, {S, yTop, -S}, {S, yBot, -S}, {S, yBot, S}, {-1, 0, 0}, white, 1.0f, 1.0f);
        sky.addQuad({S, yTop, -S}, {-S, yTop, -S}, {-S, yBot, -S}, {S, yBot, -S}, {0, 0, 1}, white, 1.0f, 1.0f);
        sky.addQuad({-S, yTop, S}, {S, yTop, S}, {S, yBot, S}, {-S, yBot, S}, {0, 0, -1}, white, 1.0f, 1.0f);
        skyEntity_ = addStaticMesh(sky.toPackedMesh(), makeUnlitMaterial(skyTex));
    }

    // 5) 快递目标光柱（光柱 + 悬浮旋转方块 + 地面方框）
    {
        MeshBuilder pillarB, markerB, ringB;
        pillarB.addBox({0, 12.0f, 0}, {0.8f, 24.0f, 0.8f}, {1, 1, 1, 1}, 0, 0, 31);
        markerB.addRotatedBox({0, 0, 0}, 45.0f, {1.6f, 1.6f, 1.6f}, {1, 1, 1, 1}, 63);
        const float r = 6.5f;
        ringB.addBox({0, 0, -r}, {2.0f * r + 0.4f, 0.08f, 0.4f}, {1, 1, 1, 1}, 0, 0, 63);
        ringB.addBox({0, 0, r}, {2.0f * r + 0.4f, 0.08f, 0.4f}, {1, 1, 1, 1}, 0, 0, 63);
        ringB.addBox({-r, 0, 0}, {0.4f, 0.08f, 2.0f * r}, {1, 1, 1, 1}, 0, 0, 63);
        ringB.addBox({r, 0, 0}, {0.4f, 0.08f, 2.0f * r}, {1, 1, 1, 1}, 0, 0, 63);

        Material orange = makeUnlitMaterial(nullptr);
        beaconPillar_ = addStaticMesh(pillarB.toMesh(), orange);
        beaconMarker_ = addStaticMesh(markerB.toMesh(), orange);
        beaconRing_ = addStaticMesh(ringB.toMesh(), orange);
    }

    // 6) 相机（3D 主相机 + 2D HUD 相机同场景叠加）
    camera3d_ = ecs::createEntity(scene_.get());
    ecs::setComponent<ecs::Enabled>(scene_.get(), camera3d_, ecs::Enabled{true});
    ecs::setComponent<Transform3DComp>(scene_.get(), camera3d_,
        Transform3DComp{{{car_.x, 6.0f, car_.z + 12.0f}, {-15.0f, 0.0f, 0.0f}, {1, 1, 1}}});
    Camera3DComp cam3d{54.0f, 16.0f / 9.0f, 0.15f, 2800.0f, "swapchain"};
    cam3d.clearColor = glm::vec4(FOG_COLOR.x, FOG_COLOR.y, FOG_COLOR.z, 1.0f);
    ecs::setComponent<Camera3DComp>(scene_.get(), camera3d_, cam3d);
    camera2d_ = ecs::createEntity(scene_.get());
    ecs::setComponent<ecs::Enabled>(scene_.get(), camera2d_, ecs::Enabled{true});
    ecs::setComponent<Transform2DComp>(scene_.get(), camera2d_,
        Transform2DComp{Transform2D{glm::vec2(0.0f, 0.0f), 0.0f, glm::vec2(1.0f, 1.0f)}, nullptr});
    ecs::setComponent<Camera2DComp>(scene_.get(), camera2d_, Camera2DComp{1280.0f, 720.0f, "swapchain"});

    initBeaconAndHud();
    stage("systems, lights, car, sky, hud");

    // 7) 二次元角色静态摆放（本地模型 +X 为前方，经 Ry(yaw) 后正前方向量对应 (-sin(yaw+90°), -cos(yaw+90°)) 关系见实机微调）
    loadShowcaseCharacters();
    stage("showcase characters");

    // 8) 固定城「夕坂」：启动读取轻量 scene 索引；完整楼栋 prefab 与 ECS 外观/物理实体按距离流式建拆
    stage("start city streaming");
    loadCuratedTown();
    stage("load static city prefabs+scene");
    refreshCarObstacles();
    refreshNearbyWaypoints({car_.x, car_.z}, true);
    mission_.maxTargetRange = 650.0f; // 目标都在城内固定路网，不会因探索距离重掷
    mission_.reset(nearbyWaypoints_, 20261227u, {car_.x, car_.z});

    scene_->start();
    stage("scene->start");
    lastPerfTick_ = SDL_GetTicks();
    updateCamera(0.016);
    updateSky({car_.x, 5.0f, car_.z + 12.0f});
    updateInteriorsAndLights(1.0f, {car_.x, 5.0f, car_.z + 12.0f});
    stage("initial interiors & lights");
    updateBeacon();
    updateHud();
    updateMinimap();
    updateDebugStats(0.0f, true); // 启动即打印一次实体/网格统计
    stage("camera/hud/minimap/debug");
    setupDevToolPlugin();
    SDL_SetWindowTitle(window_, "无人街区 · CityBlock");
}

void CityApplication::initBeaconAndHud() {
    hudPanel_ = addHudRect(14, 12, 510, 188, C(12, 16, 26, 190), 10);
    hudSpeedPanel_ = addHudRect(1046, 14, 218, 92, C(12, 16, 26, 185), 10);
    debugPanel_ = addHudRect(1046, 114, 218, 108, C(10, 16, 24, 205), 10);
    debugLabels_.clear();
    for (int i = 0; i < 4; ++i) {
        debugLabels_.push_back(addHudLabel("", 1056.0f, 132.0f + i * 24.0f, 16, C(170, 255, 192), 29));
    }
    hudHelpPanel_ = addHudRect(290, 184, 700, 280, C(12, 16, 26, 215), 20);
    hudToastPanel_ = addHudRect(640 - 240, 536, 480, 40, C(16, 22, 32, 212), 25);

    titleLabel_ = addHudLabel("", 34, 40, 23, C(255, 218, 140), 12);
    moneyLabel_ = addHudLabel("", 34, 78, 21, C(240, 244, 250), 12);
    taskLabel_ = addHudLabel("", 34, 112, 20, C(255, 170, 90), 12);
    distLabel_ = addHudLabel("", 34, 144, 19, C(210, 222, 236), 12);
    locLabel_ = addHudLabel("", 34, 178, 18, C(150, 226, 255), 12);
    speedLabel_ = addHudLabel("0 km/h", 1155.0f, 58, 34, C(255, 255, 255), 12);
    addHudRect(100, 668, 1080, 36, C(12, 16, 26, 188), 11); // 底部提示底衬
    hintLabel_ = addHudLabel("", 640.0f, 688.0f, 17, C(235, 236, 240), 12);
    toastLabel_ = addHudLabel("", 640.0f, 556.0f, 19, C(255, 236, 170), 26);
    helpLabel_ = addHudLabel(
        "夕坂是一座手工搭建的固定大城区：4×4 个主题街区、四十余栋不同立面与屋顶的楼，都可以走进去。\n"
        "驾驶：W/S 油门倒车  A D 转向  Space 手刹  V 视角  F 下车  B 直达薄荷楼\n"
        "步行：WASD 移动  ←→ 转向  Shift 奔跑  Space 跳跃  E 操作准星家具  左键拿/放物品  B 薄荷楼\n"
        "二次元角色：C 站到角色身旁，G 角色近景环绕相机（←→ 环绕、↑↓ 远近）。车载 V 循环切换追尾/车头/高位/全城鸟瞰视角。\n"
        "调试信息：右上角实时显示帧率、实体数与三角形数；F3 开关调试面板，P 立即向控制台打印详细统计。\n"
        "人工验收工具（DevToolPlugin）：F5 热重读预制体/场景 JSON 立即重摆；F8 截屏弹备注条（Enter 带备注保存 / Esc 无备注直接存本条），连同坐标与附近实例写入 feedback/。\n"
        "物流光柱玩法保留：橙色取货 -> 绿色送达拿钱；左下角小地图可看周边道路与楼块。",
        640.0f, 322.0f, 18, C(228, 234, 244), 22);
    if (auto* lbl = ecs::getComponentPtr<TextLabelComp>(scene_.get(), helpLabel_)) lbl->wrapWidth = 660;

    interactPanel_ = addHudRect(420, 592, 440, 42, C(14, 20, 32, 220), 23);
    interactLabel_ = addHudLabel("", 640.0f, 613.0f, 20, C(255, 236, 160), 24);
    crosshairHorizontal_ = addHudRect(634, 359, 12, 2, C(245, 248, 252, 220), 22);
    crosshairVertical_ = addHudRect(639, 354, 2, 12, C(245, 248, 252, 220), 22);
    setLabelVisible(crosshairHorizontal_, false);
    setLabelVisible(crosshairVertical_, false);
    setLabelVisible(interactPanel_, false);
    setLabelVisible(interactLabel_, false);
    notePanel_ = addHudRect(210, 164, 860, 392, C(24, 26, 36, 244), 40);
    noteTitleLabel_ = addHudLabel("", 640.0f, 206.0f, 25, C(255, 214, 132), 41);
    noteBodyLabel_ = addHudLabel("", 640.0f, 340.0f, 20, C(238, 240, 246), 41);
    noteHintLabel_ = addHudLabel("[E / Esc] 合上", 640.0f, 526.0f, 17, C(170, 210, 240), 41);
    for (Entity ne : {notePanel_, noteTitleLabel_, noteBodyLabel_, noteHintLabel_}) setLabelVisible(ne, false);
    if (auto* nl = ecs::getComponentPtr<TextLabelComp>(scene_.get(), noteBodyLabel_)) {
        nl->wrapWidth = 780.0f;
    }
    minimapFrame_ = addHudRect(12, 206, 200, 200, C(224, 232, 242, 255), 14);
    minimapBg_ = addHudRect(16, 210, 192, 192, C(20, 27, 38, 255), 15);
    minimapPool_.reserve(MINIMAP_POOL_SIZE);
    for (int i = 0; i < MINIMAP_POOL_SIZE; ++i) {
        minimapPool_.push_back(ecs2d::createColorRect2D(scene_.get(), 0.0f, 0.0f, 2.0f, 2.0f,
                                                        {1.0f, 1.0f, 1.0f, 0.0f}, 30 + i, false));
    }
    addHudRect(46, 411, 10, 10, C(96, 242, 214), 31);
    addHudLabel("薄荷楼（小地图绿金点）", 136.0f, 416.0f, 14, C(190, 255, 230), 31);
}

float CityApplication::distToAABB(float px, float pz, const city::AABB& box) const {
    const float dx = std::max({box.minX - px, 0.0f, px - box.maxX});
    const float dz = std::max({box.minZ - pz, 0.0f, pz - box.maxZ});
    return std::sqrt(dx * dx + dz * dz);
}

float CityApplication::distToLoadedChunk(const LoadedChunk& ch, float px, float pz) const {
    return distToAABB(px, pz, city::AABB{ch.data.minX, ch.data.minZ, ch.data.maxX, ch.data.maxZ});
}

void CityApplication::attachLoadedSector(LoadedChunk& ch) {
    if (!ch.buildings.empty()) throw std::logic_error("重复挂接已加载街区");
    for (auto& bd : ch.sector->buildings) {
        LoadedBuilding lb;
        lb.data = &bd;
        if (bd.uid == showcaseBuildingUid_) {
            const auto itP = showcasePlacedByUid_.find(bd.uid);
            if (itP != showcasePlacedByUid_.end()) lb.prefabs = &itP->second;
        }
        ch.buildings.push_back(std::move(lb));
    }
    loadedChunks_.push_back(&ch);
    buildingCount_ += static_cast<int>(ch.buildings.size());
    obstaclesDirty_ = true;
    walkCacheDirty_ = true;
}

void CityApplication::refreshNearbyWaypoints(glm::vec2 focus, bool force) {
    const float dx = focus.x - lastWaypointRefreshPos_.x, dz = focus.y - lastWaypointRefreshPos_.y;
    if (!force && !nearbyWaypoints_.empty() && dx * dx + dz * dz < 256.0f * 256.0f) return;
    nearbyWaypoints_.clear();
    constexpr float radius = 600.0f;
    for (const city::Vec2& wp : townPlan_.roadWaypoints) {
        const float wx = wp.x - focus.x, wz = wp.z - focus.y;
        if (wx * wx + wz * wz <= radius * radius) nearbyWaypoints_.push_back(wp);
    }
    lastWaypointRefreshPos_ = focus;
}

void CityApplication::loadCuratedTown() {
    const Uint64 loadT0 = SDL_GetTicks();
    Uint64 loadLast = loadT0;
    auto loadStage = [&](const char* name) {
        const Uint64 now = SDL_GetTicks();
        std::printf("[CityBlock][TownInit] %-24s +%llu ms (累计 %llu ms)\n", name,
                    static_cast<unsigned long long>(now - loadLast),
                    static_cast<unsigned long long>(now - loadT0));
        std::fflush(stdout);
        loadLast = now;
    };
    std::string assetError;
    if (!cityAssets_.load(citycfg::CITY_ASSET_DIR, assetError))
        throw std::runtime_error("加载静态城市资产失败: " + assetError);
    loadStage("city index + shared");
    cityAssets_.copyTownPlan(townPlan_);
    loadStage("copy town plan");
    buildingCount_ = 0;
    const int coreSx = citycfg::TOWN_GRID_BLOCKS / 2, coreSz = citycfg::TOWN_GRID_BLOCKS / 2;
    const size_t coreIndex = static_cast<size_t>(coreSx) * (citycfg::TOWN_GRID_BLOCKS + 1) + coreSz;

    // 薄荷楼交互仍是独立 JSON 场景，叠加在已加载的普通楼栋完整数据上。
    prefabLib_.loadFromDirectory("assets/prefabs");
    const city::PrefabScene sc = city::PrefabScene::loadFromFile("assets/scenes/mint_house.json", prefabLib_);
    int targetIdx = -1;
    cityAssets_.loadSectorBuildings(townPlan_.sectors[coreIndex]); // 交互主楼及其 F5 基底常驻，其余楼栋随分桶装载
    auto& coreBuildings = townPlan_.sectors[coreIndex].buildings;
    for (size_t i = 0; i < coreBuildings.size(); ++i) {
        if (std::fabs(coreBuildings[i].cx - sc.matchCx) < 0.05f &&
            std::fabs(coreBuildings[i].cz - sc.matchCz) < 0.05f) {
            if (targetIdx >= 0) throw std::runtime_error("场景 JSON buildingCenter 匹配到多栋楼");
            targetIdx = static_cast<int>(i);
        }
    }
    if (targetIdx < 0) throw std::runtime_error("场景 JSON 指定的 buildingCenter 在中心街区找不到楼栋");
    city::BuildingInstance& master = coreBuildings[static_cast<size_t>(targetIdx)];
    showcaseMasterData_ = &master;
    showcaseBaseBuilding_ = master; // 干净基底副本（尚未叠加预制体 AABB）
    hasShowcaseBaseBuilding_ = true;
    std::vector<city::PlacedPrefab> placed = city::applyPrefabSceneToBuilding(master, prefabLib_, sc);
    showcaseBuildingUid_ = master.uid;
    showcasePlacedByUid_[showcaseBuildingUid_] = std::move(placed);
    syncShowcaseParticleEffects();
    showcaseRoomTitles_.clear();
    for (const auto& kv : sc.roomTitles) showcaseRoomTitles_[kv.first] = kv.second;
    for (auto& sec : townPlan_.sectors) {
        for (auto& sb : sec.buildings) {
            if (sb.uid == showcaseBuildingUid_) sb = master;
        }
    }
    loadStage("prefabs + mint scene");
    {
        const auto& d0 = master.exteriorDoorPoints.empty() ? master.lampPoints.front() : master.exteriorDoorPoints[0];
        showcaseFrontDoor_ = glm::vec2(d0.x, d0.z);
        showcaseCenterXZ_ = glm::vec2(master.cx, master.cz);
        float inX, inZ;
        master.localToWorld(city::CORR_W * 0.5f, master.id - 1.5f, inX, inZ);
        float dx = inX - showcaseFrontDoor_.x, dz = inZ - showcaseFrontDoor_.y;
        const float len = std::sqrt(dx * dx + dz * dz);
        if (len > 1e-3f) showcaseInward_ = glm::vec2(dx / len, dz / len);

        // 正门上方实体「薄荷楼」发光牌匾：文字渲染到不透明底板（3D 管线无 alpha 混合，底板不透明最稳），surface 由本类手动释放
        TTF_Font* signFont = TTF_OpenFont(FONT_PATH, 76.0f);
        if (signFont == nullptr) throw std::runtime_error("打开薄荷楼牌匾字体失败");
        const std::string signText = "薄荷楼";
        SDL_Surface* txtSurf = TTF_RenderText_Blended(signFont, signText.c_str(), signText.size(), SDL_Color{236, 255, 244, 255});
        TTF_CloseFont(signFont);
        if (txtSurf == nullptr) throw std::runtime_error("渲染薄荷楼牌匾文字失败");
        const int bw = 512, bh = 160;
        SDL_Surface* board = SDL_CreateSurface(bw, bh, SDL_PIXELFORMAT_RGBA32);
        if (board == nullptr) {
            SDL_DestroySurface(txtSurf);
            throw std::runtime_error("创建薄荷楼牌匾底板失败");
        }
        SDL_FillSurfaceRect(board, nullptr, SDL_MapSurfaceRGBA(board, 22, 44, 42, 255));
        const Uint32 borderCol = SDL_MapSurfaceRGBA(board, 112, 228, 204, 255);
        const SDL_Rect bTop{0, 0, bw, 8}, bBot{0, bh - 8, bw, 8}, bLeft{0, 0, 8, bh}, bRight{bw - 8, 0, 8, bh};
        SDL_FillSurfaceRect(board, &bTop, borderCol);
        SDL_FillSurfaceRect(board, &bBot, borderCol);
        SDL_FillSurfaceRect(board, &bLeft, borderCol);
        SDL_FillSurfaceRect(board, &bRight, borderCol);
        SDL_Rect dstRect{(bw - txtSurf->w) / 2, (bh - txtSurf->h) / 2, txtSurf->w, txtSurf->h};
        SDL_BlitSurface(txtSurf, nullptr, board, &dstRect);
        SDL_DestroySurface(txtSurf);
        SDL_Surface* signRgba = SDL_ConvertSurface(board, SDL_PIXELFORMAT_RGBA32);
        SDL_DestroySurface(board);
        if (signRgba == nullptr) throw std::runtime_error("转换薄荷楼牌匾像素格式失败");
        trackSurface(signRgba); // 登记进 ownedSurfaces_，析构统一 SDL_DestroySurface

        // 牌匾挂在门楣上方、朝街面外凸 0.32m 防墙面深度闪烁；尺寸 3.2×1.0m 与 512×160 贴图等比
        const glm::vec3 n(-showcaseInward_.x, 0.0f, -showcaseInward_.y);
        const glm::vec3 up(0.0f, 1.0f, 0.0f);
        const glm::vec3 right = glm::normalize(glm::cross(up, n));
        const glm::vec3 c(showcaseFrontDoor_.x + n.x * 0.32f, 3.60f, showcaseFrontDoor_.y + n.z * 0.32f);
        const float hw = 1.60f, hh = 0.50f;
        MeshBuilder signMesh;
        signMesh.addQuad(c - right * hw + up * hh, c + right * hw + up * hh,
                         c + right * hw - up * hh, c - right * hw - up * hh,
                         n, glm::vec4(1.0f), 1.0f, 1.0f);
        addStaticMesh(signMesh.toPackedMesh(), makeUnlitMaterial(signRgba));
    }

    // 大地围裙来自独立 prefab；道路、人行道、标线仍随分桶外观建拆。
    groundEntity_ = addStaticMesh(cityAssets_.buildGroundMesh(), trimMat_);

    // 全城地面物理盒只建一次（供纸箱/垃圾桶落地；动态道具只在近距分桶激活时生成）
    {
        const Entity ge = ecs::createEntity(scene_.get());
        ecs::setComponent<Transform3DComp>(scene_.get(), ge,
            Transform3DComp{{{0.0f, city::SIDEWALK_Y - 1.0f, 0.0f}, {0, 0, 0}, {1, 1, 1}}});
        RigidBody3DComp rb{};
        rb.bodyType = b3_staticBody;
        rb.shape = PhysicsShape3D::Box;
        rb.halfExtents = {citycfg::TOWN_BOUND + 5.0f, 1.0f, citycfg::TOWN_BOUND + 5.0f};
        rb.friction = 0.7f;
        ecs::setComponent<RigidBody3DComp>(scene_.get(), ge, rb);
    }
    loadStage("ground + static physics");

    // 通用流式器负责距离状态与事件；启动只挂轻量索引，完整楼栋数据和 ECS 实体按距离建拆
    streamer_.clear();
    gameengine::SectorStreamerConfig streamCfg{};
    streamCfg.detailDist = citycfg::SECTOR_DETAIL_DIST;
    streamCfg.coarseDist = citycfg::SECTOR_COARSE_DIST;
    streamCfg.unloadDist = citycfg::SECTOR_UNLOAD_DIST;
    streamCfg.activeDist = citycfg::SECTOR_ACTIVE_DIST;
    streamCfg.deactiveDist = citycfg::SECTOR_DEACTIVE_DIST;
    streamer_.configure(streamCfg);

    // 各分桶只登记数据：外观网格由 updateSectorStreaming 按距离建拆，物理体/道具由 setChunkActive 近距激活
    for (size_t si = 0; si < townPlan_.sectors.size(); ++si) {
        city::TownSector& sec = townPlan_.sectors[si];
        LoadedChunk lc;
        lc.data.cx = sec.sx; lc.data.cz = sec.sz;
        lc.data.minX = sec.minX; lc.data.maxX = sec.maxX;
        lc.data.minZ = sec.minZ; lc.data.maxZ = sec.maxZ;
        lc.sector = &sec;
        auto it = chunks_.emplace(std::make_pair(sec.sx, sec.sz), std::move(lc)).first;
        attachLoadedSector(it->second);
        streamer_.addSector(sec.minX, sec.minZ, sec.maxX, sec.maxZ, &it->second);
    }
    loadStage("register sectors");

    // 出生点最近的分桶先建；其余外观按每帧预算渐进装载，完整楼栋 JSON 不再启动时一次读完。
    updateSectorStreaming({car_.x, 5.0f, car_.z + 12.0f}, 1);
    loadStage("initial sector streaming");

    obstaclesDirty_ = true;
    walkCacheDirty_ = true;
}

void CityApplication::setChunkActive(LoadedChunk& ch, bool active) {
    if (active == ch.active) return;
    if (!active) {
        for (const Entity e : ch.allEntities) {
            if (ecs::isEntityAlive(scene_.get(), e)) {
                physics_->removeBody(e);
                ecs::destroyEntity(scene_.get(), e);
            }
        }
        ch.allEntities.clear();
        ch.propEntities.clear();
        ch.propCooldowns.clear();
        ch.active = false;
        const bool visible = ch.solidEntity != 0 || ch.emissiveEntity != 0 || ch.roadEntity != 0 || ch.walkEntity != 0;
        const bool residentShowcase = std::any_of(ch.sector->buildings.begin(), ch.sector->buildings.end(),
            [&](const city::BuildingInstance& b) { return b.uid == showcaseBuildingUid_; });
        const bool interiorResident = std::any_of(ch.buildings.begin(), ch.buildings.end(),
            [](const LoadedBuilding& b) { return b.interiorEnabled; });
        if (!visible && !residentShowcase && !interiorResident && cityAssets_.sectorBuildingsLoaded(*ch.sector)) {
            cityAssets_.unloadSectorBuildings(*ch.sector);
            obstaclesDirty_ = true;
            walkCacheDirty_ = true;
        }
        return;
    }
    auto addStaticPhysicsBox = [&](const city::Box3& box) {
        const Entity be = ecs::createEntity(scene_.get());
        const float w = box.maxX - box.minX, h = box.maxY - box.minY, d = box.maxZ - box.minZ;
        ecs::setComponent<Transform3DComp>(scene_.get(), be,
            Transform3DComp{{{(box.minX + box.maxX) * 0.5f, (box.minY + box.maxY) * 0.5f,
                              (box.minZ + box.maxZ) * 0.5f}, {0, 0, 0}, {1, 1, 1}}});
        RigidBody3DComp rb{};
        rb.bodyType = b3_staticBody;
        rb.shape = PhysicsShape3D::Box;
        rb.halfExtents = {w * 0.5f, h * 0.5f, d * 0.5f};
        ecs::setComponent<RigidBody3DComp>(scene_.get(), be, rb);
        ch.allEntities.push_back(be);
    };
    auto sameBox = [](const city::Box3& a, const city::Box3& b) {
        return a.minX == b.minX && a.minY == b.minY && a.minZ == b.minZ &&
               a.maxX == b.maxX && a.maxY == b.maxY && a.maxZ == b.maxZ;
    };
    for (const auto& bd : ch.sector->buildings) {
        if (bd.uid != showcaseBuildingUid_) {
            const float h = city::INTERIOR_FLOOR_Y0 + bd.floors * city::FLOOR_H;
            addStaticPhysicsBox(city::Box3{bd.footprint.minX, 0.0f, bd.footprint.minZ,
                                           bd.footprint.maxX, h, bd.footprint.maxZ});
            continue;
        }

        // 薄荷楼不能再用整楼实心代理，否则抽屉内的杯子会被直接弹出。使用真实墙、楼板和家具盒。
        std::vector<city::Box3> boxes = bd.blockers;
        boxes.insert(boxes.end(), bd.supportBoxes.begin(), bd.supportBoxes.end());
        const auto placedIt = showcasePlacedByUid_.find(bd.uid);
        if (placedIt != showcasePlacedByUid_.end()) {
            for (const auto& pp : placedIt->second) {
                if (!pp.def->physicalContainer) continue;
                boxes.erase(std::remove_if(boxes.begin(), boxes.end(), [&](const city::Box3& box) {
                    return std::any_of(pp.solidBoxes.begin(), pp.solidBoxes.end(),
                                       [&](const city::Box3& own) { return sameBox(box, own); });
                }), boxes.end());
                boxes.insert(boxes.end(), pp.physicsSolidBoxes.begin(), pp.physicsSolidBoxes.end());
            }
        }
        std::vector<city::Box3> uniqueBoxes;
        uniqueBoxes.reserve(boxes.size());
        for (const auto& box : boxes) {
            const bool duplicate = std::any_of(uniqueBoxes.begin(), uniqueBoxes.end(),
                                               [&](const city::Box3& old) { return sameBox(box, old); });
            if (!duplicate) uniqueBoxes.push_back(box);
        }
        for (const auto& box : uniqueBoxes) addStaticPhysicsBox(box);
    }
    for (const auto& ps : ch.sector->props) {
        const Entity pe = addStaticMesh(cityAssets_.buildPropMesh(ps), trimMat_, {ps.x, city::SIDEWALK_Y + ps.sy * 0.5f + 0.04f, ps.z});
        RigidBody3DComp prb{};
        prb.bodyType = b3_dynamicBody;
        prb.shape = PhysicsShape3D::Box;
        prb.halfExtents = {ps.sx * 0.5f, ps.sy * 0.5f, ps.sz * 0.5f};
        prb.mass = 3.5f;
        prb.friction = 0.5f;
        prb.restitution = 0.15f;
        prb.linearDamping = 0.12f;
        prb.angularDamping = 0.15f;
        ecs::setComponent<RigidBody3DComp>(scene_.get(), pe, prb);
        ch.allEntities.push_back(pe);
        ch.propEntities.push_back(pe);
        ch.propCooldowns.push_back(0.0f);
    }
    // 喷泉池/钟楼底座等额外静态碰撞（防纸箱穿模；步行碰撞在 refreshWalkCollisionCache 里合入全局表）
    for (const auto& a : ch.sector->siteObstacles) {
        const Entity be = ecs::createEntity(scene_.get());
        const float w = a.maxX - a.minX, d = a.maxZ - a.minZ;
        ecs::setComponent<Transform3DComp>(scene_.get(), be,
            Transform3DComp{{{(a.minX + a.maxX) * 0.5f, 5.0f, (a.minZ + a.maxZ) * 0.5f}, {0, 0, 0}, {1, 1, 1}}});
        RigidBody3DComp rb{};
        rb.bodyType = b3_staticBody;
        rb.shape = PhysicsShape3D::Box;
        rb.halfExtents = {w * 0.5f, 5.0f, d * 0.5f};
        ecs::setComponent<RigidBody3DComp>(scene_.get(), be, rb);
        ch.allEntities.push_back(be);
    }
    ch.active = true;
}

void CityApplication::updateSectorStreaming(const glm::vec3& focusPos, int meshBudget) {
    const glm::vec2 actor = activeActorXZ();
    gameengine::SectorStreamerConfig streamCfg = streamer_.config();
    streamCfg.meshBudget = meshBudget;
    streamer_.configure(streamCfg);
    streamer_.update(focusPos.x, focusPos.z, actor.x, actor.y, sectorLodEvents_, sectorActiveEvents_);

    auto clearChunkMeshes = [this](LoadedChunk& ch) {
        if (ch.solidEntity != 0 && ecs::isEntityAlive(scene_.get(), ch.solidEntity)) ecs::destroyEntity(scene_.get(), ch.solidEntity);
        if (ch.emissiveEntity != 0 && ecs::isEntityAlive(scene_.get(), ch.emissiveEntity)) ecs::destroyEntity(scene_.get(), ch.emissiveEntity);
        if (ch.roadEntity != 0 && ecs::isEntityAlive(scene_.get(), ch.roadEntity)) ecs::destroyEntity(scene_.get(), ch.roadEntity);
        if (ch.walkEntity != 0 && ecs::isEntityAlive(scene_.get(), ch.walkEntity)) ecs::destroyEntity(scene_.get(), ch.walkEntity);
        ch.solidEntity = 0; ch.emissiveEntity = 0; ch.roadEntity = 0; ch.walkEntity = 0;
    };
    auto attachChunkMeshes = [this](LoadedChunk& ch, TownStaticMeshes tm) {
        ch.roadEntity = addStaticMesh(std::move(tm.road), roadMat_);
        ch.walkEntity = addStaticMesh(std::move(tm.walk), walkMat_);
        ch.solidEntity = addStaticMesh(std::move(tm.solid), trimMat_);
        ch.emissiveEntity = addStaticMesh(std::move(tm.emissive), unlitMat_);
    };

    // 距离事件立即挂上道路/环境和轻量楼体 LOD；正式 JSON 未完成时不再留一整片绿地。
    for (const gameengine::SectorLodEvent& ev : sectorLodEvents_) {
        LoadedChunk& ch = *static_cast<LoadedChunk*>(streamer_.sector(ev.index).user);
        clearChunkMeshes(ch);
        const bool residentShowcase = std::any_of(ch.sector->buildings.begin(), ch.sector->buildings.end(),
            [&](const city::BuildingInstance& b) { return b.uid == showcaseBuildingUid_; });
        if (ev.lod >= 0) {
            ch.pendingMeshLod = ev.lod;
            ch.meshPending = ev.lod == 1 && !cityAssets_.sectorBuildingsLoaded(*ch.sector);
            // 低模来自独立轻量 prefab，未加载完整 JSON 也能立即显示真实建筑；近处再异步升级高清。
            attachChunkMeshes(ch, cityAssets_.buildSectorMeshes(*ch.sector, ev.lod == 1));
        } else {
            ch.meshPending = false;
            if (!residentShowcase && !ch.active) {
                const bool interiorResident = std::any_of(ch.buildings.begin(), ch.buildings.end(),
                    [](const LoadedBuilding& b) { return b.interiorEnabled; });
                if (!interiorResident) {
                    cityAssets_.unloadSectorBuildings(*ch.sector);
                    obstaclesDirty_ = true;
                    walkCacheDirty_ = true;
                }
            }
        }
    }

    // 每帧只推进镜头前方最近的待加载桶，避免所有远景一起涌入队列、真正要看的楼反而最后出现。
    glm::vec2 viewForward{0.0f, -1.0f};
    if (const auto* camTc = ecs::getComponentPtr<Transform3DComp>(scene_.get(), camera3d_)) {
        const float yaw = camTc->transform.rotation.y * PI_F / 180.0f;
        viewForward = {-std::sin(yaw), -std::cos(yaw)};
    }
    auto loadPriority = [&](const LoadedChunk* ch) {
        const float dx = (ch->data.minX + ch->data.maxX) * 0.5f - focusPos.x;
        const float dz = (ch->data.minZ + ch->data.maxZ) * 0.5f - focusPos.z;
        const float len = std::sqrt(dx * dx + dz * dz);
        const float facing = len > 0.001f ? (dx * viewForward.x + dz * viewForward.y) / len : 1.0f;
        return distToLoadedChunk(*ch, focusPos.x, focusPos.z) + (1.0f - facing) * 100.0f;
    };
    std::vector<LoadedChunk*> pending;
    for (LoadedChunk* ch : loadedChunks_) if (ch->meshPending) pending.push_back(ch);
    std::stable_sort(pending.begin(), pending.end(), [&](const LoadedChunk* a, const LoadedChunk* b) {
        return loadPriority(a) < loadPriority(b);
    });

    // JSON 文件与解析在后台完成；只有这里会触碰主线程的楼栋实例、ECS 和 GPU 网格。
    int remainingMeshBuilds = meshBudget <= 0 ? -1 : meshBudget;
    for (LoadedChunk* ch : pending) {
        if (remainingMeshBuilds == 0) break;
        if (!cityAssets_.streamSectorBuildings(*ch->sector)) break;
        obstaclesDirty_ = true;
        walkCacheDirty_ = true;
        if (remainingMeshBuilds > 0) --remainingMeshBuilds;
        clearChunkMeshes(*ch); // 正式 prefab 整体替换轻量外壳，避免两个版本叠画。
        attachChunkMeshes(*ch, cityAssets_.buildSectorMeshes(*ch->sector, ch->pendingMeshLod == 1));
        ch->meshPending = false;
    }

    // 物理体/道具激活跟随玩家（不跟随俯瞰相机）
    for (const gameengine::SectorActiveEvent& ev : sectorActiveEvents_) {
        LoadedChunk& ch = *static_cast<LoadedChunk*>(streamer_.sector(ev.index).user);
        setChunkActive(ch, ev.active);
    }
}

void CityApplication::updateDebugStats(double deltaTime, bool forcePrint) {
    // FPS 用真实墙钟时间窗口（0.4s 平均），不受 deltaTime 0.1s 上限截断影响
    const uint64_t now = SDL_GetTicks();
    const double rawDt = (lastPerfTick_ != 0 && now > lastPerfTick_) ? static_cast<double>(now - lastPerfTick_) / 1000.0 : 0.016;
    lastPerfTick_ = now;
    fpsWindowSec_ += static_cast<float>(rawDt);
    fpsFrames_ += 1;
    if (fpsWindowSec_ >= 0.4f) {
        measuredFps_ = static_cast<float>(fpsFrames_) / fpsWindowSec_;
        measuredMs_ = fpsWindowSec_ * 1000.0f / static_cast<float>(fpsFrames_);
        fpsWindowSec_ = 0.0f;
        fpsFrames_ = 0;
    }

    consoleStatTimer_ -= static_cast<float>(deltaTime);
    debugHudTimer_ -= static_cast<float>(deltaTime);
    if (!forcePrint && debugHudTimer_ > 0.0f && consoleStatTimer_ > 0.0f) return;
    const bool doConsole = forcePrint || consoleStatTimer_ <= 0.0f;
    const bool doHud = forcePrint || debugHudTimer_ <= 0.0f;
    if (doHud) debugHudTimer_ = 0.25f;
    if (doConsole) consoleStatTimer_ = 1.0f;

    const int alive = static_cast<int>(scene_->aliveEntities.size());
    const auto d3List = ecs::getEntities<Drawable3DFlag>(scene_.get());
    const auto d2List = ecs::getEntities<Drawable2DFlag>(scene_.get());
    int d3Enabled = 0, tris = 0, lightsOn = 0;
    for (Entity e : d3List) {
        const auto* en = ecs::getComponentPtr<ecs::Enabled>(scene_.get(), e);
        if (en != nullptr && !en->value) continue;
        ++d3Enabled;
        // Mesh::indices 每个 ivec3 就是一个三角形，不能再乘 3
        if (const auto* d = ecs::getComponentPtr<Drawable3DFlag>(scene_.get(), e)) tris += static_cast<int>(d->mesh.indices.size());
    }
    for (Entity e : lightPoolEntities_) {
        const auto* en = ecs::getComponentPtr<ecs::Enabled>(scene_.get(), e);
        if (en != nullptr && en->value) ++lightsOn;
    }
    int interiorsOn = 0;
    for (const LoadedChunk* ch : loadedChunks_) {
        for (const auto& lb : ch->buildings) if (lb.interiorEnabled) ++interiorsOn;
    }

    if (doHud && !debugLabels_.empty()) {
        char l0[64], l1[64], l2[64], l3[64];
        std::snprintf(l0, sizeof(l0), "FPS %.1f (%.1f ms)", measuredFps_, measuredMs_);
        std::snprintf(l1, sizeof(l1), "实体总数 %d", alive);
        std::snprintf(l2, sizeof(l2), "3D %d / 2D %d", d3Enabled, static_cast<int>(d2List.size()));
        std::snprintf(l3, sizeof(l3), "三角 %dK · 楼 %d", (tris + 500) / 1000, buildingCount_);
        setLabelLeft(debugLabels_[0], l0, 1056.0f, 132.0f, 16);
        setLabelLeft(debugLabels_[1], l1, 1056.0f, 156.0f, 16);
        setLabelLeft(debugLabels_[2], l2, 1056.0f, 180.0f, 16);
        setLabelLeft(debugLabels_[3], l3, 1056.0f, 204.0f, 16);
        setLabelVisible(debugPanel_, debugHudVisible_);
        for (Entity lbl : debugLabels_) setLabelVisible(lbl, debugHudVisible_);
    }

    if (doConsole) {
        std::printf("[CityBlock] FPS=%.1f (%.1fms) | 存活实体=%d | 3D网格=%d(启用%d) | 2D精灵=%d | 楼栋=%d(室内开%d) | 启用三角面≈%d | 点光源=%d | 预制体实例=%d/%d\n",
                    measuredFps_, measuredMs_, alive, static_cast<int>(d3List.size()), d3Enabled,
                    static_cast<int>(d2List.size()), buildingCount_, interiorsOn, tris, lightsOn,
                    prefabRuntime_ ? static_cast<int>(prefabRuntime_->spawnedInstanceCount()) : 0,
                    prefabRuntime_ ? static_cast<int>(prefabRuntime_->trackedInstanceCount()) : 0);
        std::fflush(stdout);
        if (forcePrint) {
            int roadAlive = 0, roadEnabled = 0, roadEmpty = 0;
            for (const LoadedChunk* ch : loadedChunks_) {
                if (ch->roadEntity == 0 || !ecs::isEntityAlive(scene_.get(), ch->roadEntity)) continue;
                ++roadAlive;
                const auto* enabled = ecs::getComponentPtr<ecs::Enabled>(scene_.get(), ch->roadEntity);
                if (enabled == nullptr || enabled->value) ++roadEnabled;
                const auto* drawable = ecs::getComponentPtr<Drawable3DFlag>(scene_.get(), ch->roadEntity);
                if (drawable == nullptr || drawable->mesh.vertexCount() == 0 || drawable->mesh.indices.empty()) ++roadEmpty;
            }
            std::printf("[RenderDiag] 道路实体=%d 启用=%d 空网格=%d\n",
                        roadAlive, roadEnabled, roadEmpty);
            if (powerStripParticleEmitter_ != 0 && ecs::isEntityAlive(scene_.get(), powerStripParticleEmitter_)) {
                const auto* tr = ecs::getComponentPtr<Transform3DComp>(scene_.get(), powerStripParticleEmitter_);
                const auto* drawable = ecs::getComponentPtr<Drawable3DFlag>(scene_.get(), powerStripParticleEmitter_);
                const auto* enabled = ecs::getComponentPtr<ecs::Enabled>(scene_.get(), powerStripParticleEmitter_);
                const glm::vec3 pos = tr != nullptr ? tr->transform.position : glm::vec3{0.0f};
                std::printf("[SparkDiag] 实体=%u 启用=%d 存活粒子=%zu 位置=(%.3f,%.3f,%.3f) 顶点=%zu 三角=%zu revision=%u\n",
                            powerStripParticleEmitter_, enabled == nullptr || enabled->value,
                            particleSystem_->aliveCount(powerStripParticleEmitter_), pos.x, pos.y, pos.z,
                            drawable != nullptr ? drawable->mesh.vertexCount() : size_t{0},
                            drawable != nullptr ? drawable->mesh.indices.size() : size_t{0},
                            drawable != nullptr ? drawable->mesh.revision : 0u);
            } else {
                std::printf("[SparkDiag] 发射器不存在\n");
            }
            std::fflush(stdout);
        }
    }
}

void CityApplication::refreshCarObstacles() {
    const float dx = car_.x - carObstacleX_, dz = car_.z - carObstacleZ_;
    if (!obstaclesDirty_ && dx * dx + dz * dz < 32.0f * 32.0f) return;
    carObstacles_.clear();
    for (const LoadedChunk* ch : loadedChunks_) {
        if (distToLoadedChunk(*ch, car_.x, car_.z) > 80.0f) continue;
        for (const auto& b : ch->buildings) carObstacles_.push_back(b.data->footprint);
        carObstacles_.insert(carObstacles_.end(), ch->sector->siteObstacles.begin(), ch->sector->siteObstacles.end());
    }
    carObstacleX_ = car_.x; carObstacleZ_ = car_.z;
    obstaclesDirty_ = false;
}

void CityApplication::refreshWalkCollisionCache(bool force) {
    if (!force && !walkCacheDirty_) {
        const float dx = walker_.x - walkCacheX_, dz = walker_.z - walkCacheZ_;
        if (dx * dx + dz * dz < 16.0f) return; // 距上次缓存中心移动 < 4m 直接复用
    }
    walkSupportCache_.clear();
    walkBlockerCache_.clear();
    walkRampCache_.clear();
    for (const LoadedChunk* ch : loadedChunks_) {
        if (distToLoadedChunk(*ch, walker_.x, walker_.z) > 30.0f) continue;
        for (const auto& lb : ch->buildings) {
            if (distToAABB(walker_.x, walker_.z, lb.data->footprint) > 26.0f) continue;
            walkSupportCache_.insert(walkSupportCache_.end(), lb.data->supportBoxes.begin(), lb.data->supportBoxes.end());
            walkBlockerCache_.insert(walkBlockerCache_.end(), lb.data->blockers.begin(), lb.data->blockers.end());
            walkRampCache_.insert(walkRampCache_.end(), lb.data->ramps.begin(), lb.data->ramps.end());
        }
        for (const auto& a : ch->sector->siteObstacles)
            walkBlockerCache_.push_back(city::Box3{a.minX, 0.0f, a.minZ, a.maxX, 20.0f, a.maxZ});
    }
    walkCacheX_ = walker_.x;
    walkCacheZ_ = walker_.z;
    walkCacheDirty_ = false;
}

void CityApplication::updateInteriorsAndLights(float dt, const glm::vec3& focusPos) {
    bool interiorBuildUsed = false;
    for (LoadedChunk* ch : loadedChunks_) {
        for (auto& lb : ch->buildings) {
            const bool want = distToAABB(focusPos.x, focusPos.z, lb.data->footprint) < INTERIOR_DRAW_DIST;
            if (want && !lb.interiorEnabled) {
                if (interiorBuildUsed) continue; // 每次最多新建一个室内；其所在分桶的 JSON 装载也计入本次预算
                interiorBuildUsed = true;
                if (!cityAssets_.streamSectorBuildings(*ch->sector)) continue; // 等待后台资产，不在渲染线程解析整桶 JSON
                obstaclesDirty_ = true;
                walkCacheDirty_ = true;
                lb.interiorEntity = addStaticMesh(cityAssets_.buildBuildingInteriorMesh(*lb.data), interiorMat_);
                lb.interiorEnabled = true;
                if (lb.prefabs != nullptr && prefabRuntime_) prefabRuntime_->spawnBuilding(lb.data->uid, *lb.prefabs);
            } else if (!want && lb.interiorEnabled) {
                if (prefabRuntime_) prefabRuntime_->unloadBuilding(lb.data->uid);
                if (lb.interiorEntity != 0 && ecs::isEntityAlive(scene_.get(), lb.interiorEntity)) {
                    ecs::destroyEntity(scene_.get(), lb.interiorEntity);
                }
                lb.interiorEntity = 0;
                lb.interiorEnabled = false;
            }
        }
    }

    lightRefreshTimer_ -= dt;
    if (lightRefreshTimer_ > 0.0f) return;
    lightRefreshTimer_ = 0.12f;

    // 点光源只照亮玩家所在楼层附近：不穿墙大范围外泄到街面，也不跨楼层叠加
    const glm::vec2 actorXZ = activeActorXZ();
    const float actorLampRefY = (onFoot_ ? walker_.y : city::ROAD_Y) + 1.55f;
    struct LampCand { float d2; city::Vec3f pos; };
    std::vector<LampCand> cands;
    for (const LoadedChunk* ch : loadedChunks_) {
        for (const auto& lb : ch->buildings) {
            if (!lb.interiorEnabled) continue;
            for (const auto& lp : lb.data->lampPoints) {
                const float dx = lp.x - actorXZ.x, dy = lp.y - actorLampRefY, dz = lp.z - actorXZ.y;
                if (dx * dx + dz * dz > 14.0f * 14.0f) continue;
                if (std::fabs(dy) > 2.9f) continue;
                cands.push_back({dx * dx + dz * dz + dy * dy * 4.0f, lp});
            }
        }
    }
    std::sort(cands.begin(), cands.end(), [](const LampCand& a, const LampCand& b) { return a.d2 < b.d2; });
    for (int i = 0; i < LIGHT_POOL_COUNT; ++i) {
        const Entity e = lightPoolEntities_[static_cast<size_t>(i)];
        if (i < static_cast<int>(cands.size())) {
            const auto& lp = cands[static_cast<size_t>(i)].pos;
            if (auto* tc = ecs::getComponentPtr<Transform3DComp>(scene_.get(), e)) {
                tc->transform.position = glm::vec3(lp.x, lp.y - 0.32f, lp.z);
            }
            setEntityEnabled(e, true);
        } else {
            setEntityEnabled(e, false);
        }
    }
}

glm::vec2 CityApplication::activeActorXZ() const {
    return onFoot_ ? glm::vec2(walker_.x, walker_.z) : glm::vec2(car_.x, car_.z);
}

void CityApplication::fixed_update(double deltaTime) {
    if (quitFlag_ || !scene_) return;

    if (charInspectMode_) {
        if (prefabRuntime_) prefabRuntime_->releaseGrab();
        scene_->fixed_update(deltaTime);
        return;
    }

    if (!onFoot_) {
        float throttle = 0.0f, steer = 0.0f;
        if (InputState::isDown(SDL_SCANCODE_W) || InputState::isDown(SDL_SCANCODE_UP)) throttle += 1.0f;
        if (InputState::isDown(SDL_SCANCODE_S) || InputState::isDown(SDL_SCANCODE_DOWN)) throttle -= 1.0f;
        if (InputState::isDown(SDL_SCANCODE_D) || InputState::isDown(SDL_SCANCODE_RIGHT)) steer += 1.0f;
        if (InputState::isDown(SDL_SCANCODE_A) || InputState::isDown(SDL_SCANCODE_LEFT)) steer -= 1.0f;
        const bool handbrake = InputState::isDown(SDL_SCANCODE_SPACE);
        if (devTool_ && devTool_->isCapturingText()) { throttle = 0.0f; steer = 0.0f; } // 备注打字期间不踩油门/转向
        if (diagAutoThrottle_) throttle = 1.0f; // 临时诊断：稳定持续油门，定位后移除

        city::stepCar(car_, throttle, steer, handbrake, deltaTime);
        refreshCarObstacles();
        city::resolveCarCollisions(car_, carObstacles_, 1.35f, TOWN_BOUND); // 手工固定城区驾驶边界
        updateCarPropsImpulse(deltaTime);
        const float targetGroundY = city::groundHeightAtCity(car_.x, car_.z);
        carGroundY_ += (targetGroundY - carGroundY_) * std::min(1.0f, static_cast<float>(deltaTime) * 14.0f);
    } else {
        car_.speed = 0.0f;
        carGroundY_ = city::groundHeightAtCity(car_.x, car_.z);
        stepWalk(deltaTime);
    }

    if (prefabRuntime_) {
        if (onFoot_) prefabRuntime_->updateGrab(walkerEyePosition(), walkerViewForward(), static_cast<float>(deltaTime));
        else prefabRuntime_->releaseGrab();
    }
    scene_->fixed_update(deltaTime);
}

void CityApplication::stepWalk(double dt) {
    if (!noteOpen_ && InputState::isDown(SDL_SCANCODE_LEFT)) walkYawDeg_ += 115.0f * static_cast<float>(dt);
    if (!noteOpen_ && InputState::isDown(SDL_SCANCODE_RIGHT)) walkYawDeg_ -= 115.0f * static_cast<float>(dt);
    walkYawDeg_ = wrapDeg(walkYawDeg_);

    float fwdIn = 0.0f, sideIn = 0.0f;
    const bool typingRemark = devTool_ && devTool_->isCapturingText();
    if (!noteOpen_ && !typingRemark) {
        if (InputState::isDown(SDL_SCANCODE_W) || InputState::isDown(SDL_SCANCODE_UP)) fwdIn += 1.0f;
        if (InputState::isDown(SDL_SCANCODE_S) || InputState::isDown(SDL_SCANCODE_DOWN)) fwdIn -= 1.0f;
        if (InputState::isDown(SDL_SCANCODE_D)) sideIn += 1.0f;
        if (InputState::isDown(SDL_SCANCODE_A)) sideIn -= 1.0f;
    }

    const float r = walkYawDeg_ * PI_F / 180.0f;
    const glm::vec2 fwd(-std::sin(r), -std::cos(r));
    const glm::vec2 right(std::cos(r), -std::sin(r));
    float mx = fwd.x * fwdIn + right.x * sideIn;
    float mz = fwd.y * fwdIn + right.y * sideIn;
    const float mLen = std::sqrt(mx * mx + mz * mz);
    if (mLen > 1.0f) { mx /= mLen; mz /= mLen; }

    const bool run = !typingRemark && (InputState::isDown(SDL_SCANCODE_LSHIFT) || InputState::isDown(SDL_SCANCODE_RSHIFT));
    const float speed = run ? 6.8f : 4.0f;
    city::WalkerInput in;
    in.velX = mx * speed;
    in.velZ = mz * speed;
    in.jump = !noteOpen_ && InputState::isDown(SDL_SCANCODE_SPACE);

    refreshWalkCollisionCache(false);
    const float groundY = city::groundHeightAtCity(walker_.x, walker_.z);
    const std::vector<city::Box3>* blk = &walkBlockerCache_;
    if (prefabRuntime_ && !prefabRuntime_->dynamicColliders().empty()) {
        walkMergedBlockers_ = walkBlockerCache_;
        const auto& dyn = prefabRuntime_->dynamicColliders();
        walkMergedBlockers_.insert(walkMergedBlockers_.end(), dyn.begin(), dyn.end());
        blk = &walkMergedBlockers_;
    }
    city::stepWalker(walker_, in, dt, walkSupportCache_, walkRampCache_, *blk, groundY);
    // 固定城有明确边界，防止步行走出外环路护栏掉进虚空
    walker_.x = std::clamp(walker_.x, -(citycfg::TOWN_BOUND - 0.5f), citycfg::TOWN_BOUND - 0.5f);
    walker_.z = std::clamp(walker_.z, -(citycfg::TOWN_BOUND - 0.5f), citycfg::TOWN_BOUND - 0.5f);
    pushWalkerOutOfCar();
}

void CityApplication::pushWalkerOutOfCar() {
    // 车 OBB（半宽 1.08、半长 2.38）推出步行角色，防止人走进车壳
    const float r = car_.yawDeg * PI_F / 180.0f;
    const glm::vec2 fwd(-std::sin(r), -std::cos(r));
    const glm::vec2 right(std::cos(r), -std::sin(r));
    const float dx = walker_.x - car_.x, dz = walker_.z - car_.z;
    const float u = dx * right.x + dz * right.y; // 右向局部坐标
    const float v = dx * fwd.x + dz * fwd.y;     // 前向局部坐标
    if (std::fabs(walker_.y - carGroundY_) > 1.7f) return;

    const float hw = 1.10f, hl = 2.40f;
    const float cu = std::clamp(u, -hw, hw), cv = std::clamp(v, -hl, hl);
    float du = u - cu, dv = v - cv;
    const float d2 = du * du + dv * dv;
    const float rad = city::WALKER_RADIUS + 0.05f;
    if (d2 >= rad * rad) return;

    float nu = 0.0f, nv = 0.0f;
    if (d2 > 1e-10f) {
        const float d = std::sqrt(d2);
        nu = u + (du / d) * (rad - d + 0.01f);
        nv = v + (dv / d) * (rad - d + 0.01f);
    } else {
        // 圆心在车盒内部：沿最近面推出
        const float dl = hw + u, dr = hw - u, db = hl + v, df = hl - v;
        const float m = std::min({dl, dr, db, df});
        nu = u; nv = v;
        if (m == dl) nu = -hw - rad; else if (m == dr) nu = hw + rad;
        else if (m == db) nv = -hl - rad; else nv = hl + rad;
    }
    walker_.x = car_.x + right.x * nu + fwd.x * nv;
    walker_.z = car_.z + right.y * nu + fwd.y * nv;
    resolveWalkerCircle(walker_.x, walker_.z, walker_.y, walkBlockerCache_);
}

void CityApplication::updateCarPropsImpulse(double dt) {
    const city::Vec2 fwd = city::carForward(car_.yawDeg);
    for (LoadedChunk* ch : loadedChunks_) {
        auto& props = ch->propEntities;
        auto& cds = ch->propCooldowns;
        for (size_t i = 0; i < props.size(); ++i) {
            cds[i] = std::max(0.0f, cds[i] - static_cast<float>(dt));
            if (cds[i] > 0.0f || std::fabs(car_.speed) < 1.2f) continue;
            if (!ecs::isEntityAlive(scene_.get(), props[i])) continue;
            const auto* tc = ecs::getComponentPtr<Transform3DComp>(scene_.get(), props[i]);
            if (!tc) continue;
            const float dx = tc->transform.position.x - car_.x;
            const float dz = tc->transform.position.z - car_.z;
            if (dx * dx + dz * dz > 3.2f * 3.2f) continue;
            const float proj = dx * fwd.x + dz * fwd.z;
            if (proj < -0.8f) continue;
            const float m = 3.5f;
            const float push = std::fabs(car_.speed) * 0.85f * (car_.speed >= 0.0f ? 1.0f : -1.0f) + 5.0f;
            glm::vec3 impulse(fwd.x * push * m, m * 3.8f, fwd.z * push * m);
            impulse.x += dx * 2.5f; impulse.z += dz * 2.5f;
            physics_->applyImpulse(props[i], impulse);
            physics_->setAngularVelocity(props[i], glm::vec3(dz * 0.5f, 3.0f, -dx * 0.5f));
            cds[i] = 0.35f;
        }
    }
}

void CityApplication::placeWalkerBesideCar() {
    refreshWalkCollisionCache(true);
    const city::Vec2 right = city::carRight(car_.yawDeg);
    walker_.x = car_.x + right.x * 2.75f;
    walker_.z = car_.z + right.z * 2.75f;
    walker_.y = city::groundHeightAtCity(walker_.x, walker_.z);
    walker_.vy = 0.0f;
    walker_.grounded = true;
    resolveWalkerCircle(walker_.x, walker_.z, walker_.y, walkBlockerCache_);
    pushWalkerOutOfCar();
    walker_.y = city::sampleWalkSupport(walker_.x, walker_.z, walker_.y, 0.5f,
                                        walkSupportCache_, walkRampCache_, city::groundHeightAtCity(walker_.x, walker_.z));
    walkYawDeg_ = car_.yawDeg;
    walkPitchDeg_ = -4.0f;
    camInitialized_ = false;
}

void CityApplication::loadShowcaseCharacters() {
    const double t0 = static_cast<double>(SDL_GetPerformanceCounter());
    const double freq = static_cast<double>(SDL_GetPerformanceFrequency());
    ModelData model;
    std::string err;
    if (!loadObjModel("assets/model/anime_girl.obj", model, &err)) {
        std::cerr << "加载二次元角色模型失败: " << err << std::endl;
        return;
    }
    const double t1 = static_cast<double>(SDL_GetPerformanceCounter());
    const auto subs = splitModelByMaterial(model);
    struct Part { Material mat; Mesh mesh; };
    std::vector<Part> parts;
    parts.reserve(subs.size());
    for (const auto& sm : subs) {
        const ModelMaterial* mm = (sm.materialId >= 0 && sm.materialId < static_cast<int>(model.materials.size()))
                                      ? &model.materials[static_cast<size_t>(sm.materialId)] : nullptr;
        SDL_Surface* tex = nullptr;
        if (mm != nullptr && !mm->diffuseTexPath.empty()) {
            tex = surfaceutil::loadImageSurfaceRGBA(mm->diffuseTexPath, 2048);
        }
        if (tex != nullptr) {
            trackSurface(tex); // 登记进本类 ownedSurfaces_，析构统一 SDL_DestroySurface
        }
        const glm::vec4 vcol = (tex != nullptr)
            ? glm::vec4(1.0f, 1.0f, 1.0f, 1.0f)
            : glm::vec4(mm ? mm->diffuse.r : 0.8f, mm ? mm->diffuse.g : 0.8f, mm ? mm->diffuse.b : 0.8f, 1.0f);
        // 紧凑顶点流：3 个角色实例共享材质、拷贝网格只做整块 memcpy，不走 std::any 逐顶点堆分配
        std::vector<Vertex3D> verts;
        verts.reserve(sm.vertices.size());
        for (const auto& v : sm.vertices) {
            verts.push_back(Vertex3D{v.position, vcol, v.normal, v.uv});
        }
        Mesh mesh;
        mesh.setPackedVertices(verts);
        mesh.indices.reserve(sm.triangles.size());
        for (const auto& t : sm.triangles) {
            mesh.indices.emplace_back(static_cast<int>(t.x), static_cast<int>(t.y), static_cast<int>(t.z));
        }
        Material mat = makeFogLitMaterial(tex);
        parts.push_back(Part{mat, std::move(mesh)});
    }
    const double t2 = static_cast<double>(SDL_GetPerformanceCounter());

    auto yawForLocalPlusX = [](float fromX, float fromZ, float toX, float toZ) {
        const float dx = toX - fromX, dz = toZ - fromZ;
        return std::atan2(-dz, dx) * 180.0f / PI_F;
    };
    charSpawns_.clear();
    charSpawns_.push_back({heroCharPos_, yawForLocalPlusX(heroCharPos_.x, heroCharPos_.z, car_.x + 0.6f, car_.z - 0.8f)});
    charSpawns_.push_back({{-11.4f, 0.14f, 16.5f}, yawForLocalPlusX(-11.4f, 16.5f, 0.0f, 18.0f)});
    charSpawns_.push_back({{11.8f, 0.14f, -6.5f}, yawForLocalPlusX(11.8f, -6.5f, 2.0f, -6.0f)});
    heroCharPos_ = charSpawns_[0].pos;
    const float hyRad = charSpawns_[0].yawDeg * PI_F / 180.0f;
    heroCamFrontAngleDeg_ = std::atan2(std::cos(hyRad), -std::sin(hyRad)) * 180.0f / PI_F;

    charEntities_.clear();
    for (const auto& cs : charSpawns_) {
        const float gy = city::groundHeightAtCity(cs.pos.x, cs.pos.z);
        for (const auto& p : parts) {
            const Entity e = addStaticMesh(p.mesh, p.mat, {cs.pos.x, gy, cs.pos.z});
            if (auto* tc = ecs::getComponentPtr<Transform3DComp>(scene_.get(), e)) {
                tc->transform.rotation = {0.0f, cs.yawDeg, 0.0f};
            }
            charEntities_.push_back(e);
        }
    }
    const double t3 = static_cast<double>(SDL_GetPerformanceCounter());
    std::printf("[CityBlock][Char] obj=%.0fms split+tex+packedMesh=%.0fms spawn=%.0fms (chars=%zu parts=%zu)\n",
                (t1 - t0) * 1000.0 / freq, (t2 - t1) * 1000.0 / freq, (t3 - t2) * 1000.0 / freq,
                charSpawns_.size(), parts.size());
    std::fflush(stdout);
}

void CityApplication::teleportToHeroCharacter() {
    if (charSpawns_.empty()) return;
    charInspectMode_ = false;
    mouseLocked_ = false;
    if (window_) SDL_SetWindowRelativeMouseMode(window_, false);
    if (!onFoot_) {
        car_.speed = 0.0f;
        onFoot_ = true;
    }
    // 站在主角右前方约 2.2m 处、面向她的脸
    walker_.x = heroCharPos_.x - 1.7f;
    walker_.z = heroCharPos_.z + 1.5f;
    refreshWalkCollisionCache(true);
    pushWalkerOutOfCar();
    walker_.y = city::groundHeightAtCity(walker_.x, walker_.z);
    walker_.vy = 0.0f;
    walker_.grounded = true;
    const float dx = heroCharPos_.x - walker_.x, dz = heroCharPos_.z - walker_.z;
    walkYawDeg_ = wrapDeg(std::atan2(-dx, -dz) * 180.0f / PI_F);
    walkPitchDeg_ = -2.0f;
    camInitialized_ = false;
    setToast("已站到二次元角色身旁（左键锁鼠标环看，G 环绕近景）", 3.0f);
}

void CityApplication::toggleCarFoot() {
    if (!onFoot_) {
        if (std::fabs(car_.speed) > 5.0f) {
            setToast("车速太快，先刹停（S 或 Space）再下车", 2.0f);
            return;
        }
        car_.speed = 0.0f;
        onFoot_ = true;
        placeWalkerBesideCar();
        if (window_) SDL_SetWindowRelativeMouseMode(window_, false);
        mouseLocked_ = false;
        setToast("已下车：左键点画面开启鼠标视角，←→也能转向；走进门洞探索房间", 3.2f);
    } else {
        const float dx = walker_.x - car_.x, dz = walker_.z - car_.z;
        const float dy = std::fabs(walker_.y - carGroundY_);
        if (std::sqrt(dx * dx + dz * dz) <= 4.8f && dy < 2.5f) {
            onFoot_ = false;
            mouseLocked_ = false;
            if (window_) SDL_SetWindowRelativeMouseMode(window_, false);
            car_.speed = 0.0f;
            camInitialized_ = false;
            setToast("已上车", 1.8f);
        } else {
            setToast("离车太远（4.8m 内才能上车），按 T 可回到车旁", 2.8f);
        }
    }
}

void CityApplication::resetCarToRoad() {
    const float bestRoadX = std::round(car_.x / city::CHUNK_PITCH) * city::CHUNK_PITCH;
    const float bestRoadZ = std::round(car_.z / city::CHUNK_PITCH) * city::CHUNK_PITCH;
    const city::Vec2 fwd = city::carForward(car_.yawDeg);
    if (std::abs(car_.x - bestRoadX) <= std::abs(car_.z - bestRoadZ)) {
        car_.x = bestRoadX + 4.5f;
        car_.yawDeg = (fwd.z < 0.0f) ? 0.0f : 180.0f;
    } else {
        car_.z = bestRoadZ + 4.5f;
        car_.yawDeg = (fwd.x < 0.0f) ? -90.0f : 90.0f;
    }
    car_.speed = 0.0f;
    setToast("车辆已复位到最近马路车道", 2.2f);
}

void CityApplication::handleEvent(const SDL_Event& event) {
    if (devTool_ && devTool_->handleEvent(event)) return; // DevToolPlugin 备注输入期间消费文本/按键/鼠标事件
    if (event.type == SDL_EVENT_MOUSE_WHEEL && !onFoot_ && cameraMode_ == 0) {
        camDist_ = std::clamp(camDist_ - static_cast<float>(event.wheel.y) * 1.2f, 6.5f, 26.0f);
    } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && onFoot_ &&
               event.button.button == SDL_BUTTON_LEFT && !mouseLocked_) {
        mouseLocked_ = true;
        if (window_) SDL_SetWindowRelativeMouseMode(window_, true);
        setToast("已锁定鼠标视角：按 Esc 释放鼠标（再按一次退出）", 2.2f);
    } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && onFoot_ && mouseLocked_ &&
               event.button.button == SDL_BUTTON_LEFT && !noteOpen_ && !charInspectMode_) {
        tryToggleGrab();
    } else if (event.type == SDL_EVENT_MOUSE_MOTION && onFoot_ && mouseLocked_) {
        walkYawDeg_ = wrapDeg(walkYawDeg_ - static_cast<float>(event.motion.xrel) * 0.14f);
        walkPitchDeg_ = std::clamp(walkPitchDeg_ - static_cast<float>(event.motion.yrel) * 0.12f, -75.0f, 75.0f);
    } else if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST && mouseLocked_) {
        if (prefabRuntime_) prefabRuntime_->releaseGrab();
        mouseLocked_ = false;
        if (window_) SDL_SetWindowRelativeMouseMode(window_, false);
    }
}

void CityApplication::updateRenderDiagnostics(double deltaTime) {
    // 临时道路 A/B：F8 切换下层绿地；阴影与后处理已撤回。
    if (InputState::isPressed(SDL_SCANCODE_F8)) {
        if (auto* enabled = ecs::getComponentPtr<ecs::Enabled>(scene_.get(), groundEntity_)) {
            enabled->value = !enabled->value;
            setToast(enabled->value ? "诊断：绿地开启" : "诊断：绿地关闭", 1.5f);
        }
    }
    if (InputState::isPressed(SDL_SCANCODE_F10)) {
        diagAutoThrottle_ = !diagAutoThrottle_;
        setToast(diagAutoThrottle_ ? "诊断：持续油门开启" : "诊断：持续油门关闭", 1.5f);
    }
    if (InputState::isPressed(SDL_SCANCODE_F9)) {
        if (auto* fx = ecs::getComponentPtr<Particle3DEmitterComp>(scene_.get(), powerStripParticleEmitter_)) {
            fx->blendMode = fx->blendMode == Particle3DBlendMode::Additive
                ? Particle3DBlendMode::Alpha : Particle3DBlendMode::Additive;
            setToast(fx->blendMode == Particle3DBlendMode::Additive ? "诊断：加法火花" : "诊断：透明火花", 1.5f);
        }
    }
    if (InputState::isPressed(SDL_SCANCODE_P)) {
        updateDebugStats(deltaTime, true);
        // 等本帧上传和绘制提交后再读缓存，避免把新建道路的首帧误判为 GPU 缺失。
        roadDiagRequested_ = true;
    }
}

void CityApplication::toggleDebugPause() {
    debugPaused_ = !debugPaused_;
    debugStepRequested_ = false;
    setToast(debugPaused_ ? "帧调试：已暂停（F12 单帧，F11 继续）" : "帧调试：继续运行", 3.2f);
    updateHud();
    std::printf("[FrameStep] %s | car=(%.3f,%.3f) speed=%.3f yaw=%.3f\n",
                debugPaused_ ? "暂停" : "继续", car_.x, car_.z, car_.speed, car_.yawDeg);
    std::fflush(stdout);
}

void CityApplication::requestDebugStep() {
    if (debugPaused_) debugStepRequested_ = true;
}

bool CityApplication::consumeDebugStep() {
    if (!debugPaused_ || !debugStepRequested_) return false;
    debugStepRequested_ = false;
    std::printf("[FrameStep] 单帧 | car=(%.3f,%.3f) speed=%.3f yaw=%.3f\n",
                car_.x, car_.z, car_.speed, car_.yawDeg);
    std::fflush(stdout);
    return true;
}

void CityApplication::updatePausedDiagnostics() {
    if (!debugPaused_) return;
    updateRenderDiagnostics(0.0);
    updateHud();
    // 暂停只冻结游戏逻辑；文字属于表现层，立即刷新才能显示本次“暂停/继续”和 A/B 状态。
    if (textSystem_ != nullptr) textSystem_->update(0.0);
}

void CityApplication::update(double deltaTime) {
    if (quitFlag_ || !scene_) return;
    totalTime_ += deltaTime;
    if (toastTimer_ > 0.0f) toastTimer_ = std::max(0.0f, toastTimer_ - static_cast<float>(deltaTime));
    if (devTool_) devTool_->update(window_, scene_.get());

    const bool toolInputBlock = devTool_ && devTool_->blocksGameInput();
    if (!toolInputBlock) {
    if (InputState::isPressed(SDL_SCANCODE_ESCAPE)) {
        if (noteOpen_) {
            closeNote();
            return;
        }
        if (mouseLocked_) {
            if (prefabRuntime_) prefabRuntime_->releaseGrab();
            mouseLocked_ = false;
            if (window_) SDL_SetWindowRelativeMouseMode(window_, false);
            setToast("已释放鼠标，再按一次 Esc 退出游戏", 2.2f);
        } else {
            quitFlag_ = true;
        }
        return;
    }
    if (InputState::isPressed(SDL_SCANCODE_V)) {
        if (!onFoot_) {
            cameraMode_ = (cameraMode_ + 1) % 4;
            const char* names[4] = {"追尾视角", "车头视角", "高位俯瞰视角", "全城鸟瞰视角"};
            setToast(std::string("切换：") + names[cameraMode_], 2.0f);
            camInitialized_ = false;
        } else {
            setToast("步行模式为第一人称视角；按 F 上车后可用 V 切换车载视角", 2.4f);
        }
    }
    if (InputState::isPressed(SDL_SCANCODE_F)) toggleCarFoot();
    if (InputState::isPressed(SDL_SCANCODE_R)) {
        if (!onFoot_) resetCarToRoad();
        else setToast("步行中按 T 回到自己车旁，按 F 上车", 2.2f);
    }
    if (InputState::isPressed(SDL_SCANCODE_T) && onFoot_) {
        placeWalkerBesideCar();
        setToast("已回到车旁（靠近按 F 上车）", 2.2f);
    }
    if (InputState::isPressed(SDL_SCANCODE_E)) tryInteract();
    if (InputState::isPressed(SDL_SCANCODE_B)) teleportToShowcaseDoor();
    if (InputState::isPressed(SDL_SCANCODE_H)) helpVisible_ = !helpVisible_;
    if (InputState::isPressed(SDL_SCANCODE_G) && !charEntities_.empty()) {
        charInspectMode_ = !charInspectMode_;
        if (charInspectMode_) {
            mouseLocked_ = false;
            if (window_) SDL_SetWindowRelativeMouseMode(window_, false);
            charCamAngleDeg_ = heroCamFrontAngleDeg_ - 18.0f;
            charCamDist_ = 2.5f;
            setToast("角色近景观赏：←→ 环绕  ↑↓ 远近  再按 G 返回", 2.8f);
        }
    }
    if (InputState::isPressed(SDL_SCANCODE_C) && !charEntities_.empty()) {
        teleportToHeroCharacter();
    }
    if (charInspectMode_) {
        if (InputState::isDown(SDL_SCANCODE_LEFT)) charCamAngleDeg_ -= 85.0f * static_cast<float>(deltaTime);
        if (InputState::isDown(SDL_SCANCODE_RIGHT)) charCamAngleDeg_ += 85.0f * static_cast<float>(deltaTime);
        if (InputState::isDown(SDL_SCANCODE_UP)) charCamDist_ = std::max(1.25f, charCamDist_ - 1.8f * static_cast<float>(deltaTime));
        if (InputState::isDown(SDL_SCANCODE_DOWN)) charCamDist_ = std::min(6.5f, charCamDist_ + 1.8f * static_cast<float>(deltaTime));
    }

    // 同步小车显示位置（停车时也保持可见，可从楼里透过门洞看见自己的车）
    if (auto* tc = ecs::getComponentPtr<Transform3DComp>(scene_.get(), carEntity_)) {
        tc->transform.position = glm::vec3(car_.x, carGroundY_ + 0.01f, car_.z);
        tc->transform.rotation = glm::vec3(0.0f, car_.yawDeg, 0.0f);
    }

    if (InputState::isPressed(SDL_SCANCODE_F3)) debugHudVisible_ = !debugHudVisible_;
    updateRenderDiagnostics(deltaTime);
    } // end if (!toolInputBlock)
    updateDebugStats(deltaTime);

    const glm::vec2 actorPos = activeActorXZ();
    refreshNearbyWaypoints(actorPos);
    const auto ev = mission_.update(deltaTime, {actorPos.x, actorPos.y}, nearbyWaypoints_);
    if (ev.pickedUp) setToast("已取货！送往绿色光柱", 3.5f);
    if (ev.delivered) setToast("交付成功！ +" + std::to_string(ev.reward) + " 元，已派发下一单", 3.8f);
    if (ev.timedOut) setToast("订单超时，已自动更换新订单", 3.0f);

    if (prefabRuntime_) {
        const glm::vec2 lp = activeActorXZ();
        prefabRuntime_->update(static_cast<float>(deltaTime), lp.x, onFoot_ ? walker_.y : carGroundY_, lp.y);
    }
    updateCamera(deltaTime);
    if (auto* camTc = ecs::getComponentPtr<Transform3DComp>(scene_.get(), camera3d_)) {
        updateSky(camTc->transform.position);
        updateSectorStreaming(camTc->transform.position, citycfg::SECTOR_MESH_BUDGET);
        updateInteriorsAndLights(static_cast<float>(deltaTime), camTc->transform.position);
    }
    updateBeacon();
    updateHud();
    updateMinimap();

    // 可选自动化遥测：设置环境变量 CITY_TELEMETRY=<csv路径> 时按 0.12s 追加玩家位置/朝向/楼层，便于脚本闭环验证进楼爬楼
    if (const char* tp = SDL_getenv("CITY_TELEMETRY"); tp != nullptr && tp[0] != '\0') {
        telemetryTimer_ -= static_cast<float>(deltaTime);
        if (telemetryTimer_ <= 0.0f) {
            telemetryTimer_ = 0.12f;
            int storey = 0;
            if (onFoot_) {
                for (const LoadedChunk* ch : loadedChunks_) {
                    bool hit = false;
                    for (const auto& lb : ch->buildings) {
                        const auto& fp = lb.data->footprint;
                        if (walker_.x > fp.minX + 0.2f && walker_.x < fp.maxX - 0.2f &&
                            walker_.z > fp.minZ + 0.2f && walker_.z < fp.maxZ - 0.2f && walker_.y > 0.05f) {
                            storey = std::clamp(static_cast<int>((walker_.y - city::INTERIOR_FLOOR_Y0 + 0.5f) / city::FLOOR_H), 0, lb.data->floors - 1) + 1;
                            hit = true;
                            break;
                        }
                    }
                    if (hit) break;
                }
            }
            if (FILE* f = std::fopen(tp, "ab")) {
                std::fprintf(f, "%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%d,%d,%.4f\n",
                             totalTime_, onFoot_ ? walker_.x : car_.x, onFoot_ ? walker_.y : carGroundY_,
                             onFoot_ ? walker_.z : car_.z, onFoot_ ? walkYawDeg_ : car_.yawDeg,
                             car_.speed, onFoot_ ? 1 : 0, storey, deltaTime);
                std::fclose(f);
            }
        }
    }

    scene_->update(deltaTime);
}

void CityApplication::updateCamera(double dt) {
    auto* camTc = ecs::getComponentPtr<Transform3DComp>(scene_.get(), camera3d_);
    if (!camTc) return;

    if (charInspectMode_) {
        const float a = charCamAngleDeg_ * PI_F / 180.0f;
        const glm::vec3 target(heroCharPos_.x, heroCharPos_.y + 0.84f, heroCharPos_.z);
        const glm::vec3 pos = target + glm::vec3(std::sin(a) * charCamDist_, 0.32f, std::cos(a) * charCamDist_);
        camTc->transform.position = pos;
        const glm::vec3 d = target - pos;
        const float hDist = std::sqrt(d.x * d.x + d.z * d.z);
        camTc->transform.rotation = glm::vec3(std::atan2(d.y, std::max(hDist, 0.01f)) * 180.0f / PI_F,
                                              std::atan2(-d.x, -d.z) * 180.0f / PI_F, 0.0f);
        smoothCamPos_ = pos;
        camInitialized_ = true;
        return;
    }

    if (onFoot_) {
        camTc->transform.position = glm::vec3(walker_.x, walker_.y + 1.60f, walker_.z);
        camTc->transform.rotation = glm::vec3(walkPitchDeg_, walkYawDeg_, 0.0f);
        smoothCamPos_ = camTc->transform.position;
        camInitialized_ = true;
        return;
    }

    const city::Vec2 fwd = city::carForward(car_.yawDeg);
    if (cameraMode_ == 1) {
        const glm::vec3 eye(car_.x + fwd.x * 1.45f, carGroundY_ + 1.48f, car_.z + fwd.z * 1.45f);
        camTc->transform.position = eye;
        camTc->transform.rotation = glm::vec3(-4.0f, car_.yawDeg, 0.0f);
        smoothCamPos_ = eye;
        camInitialized_ = true;
        return;
    }

    glm::vec3 desiredPos, target;
    if (cameraMode_ == 3) {
        desiredPos = glm::vec3(car_.x - fwd.x * 48.0f, 70.0f, car_.z - fwd.z * 48.0f);
        target = glm::vec3(car_.x + fwd.x * 150.0f, 2.0f, car_.z + fwd.z * 150.0f);
    } else if (cameraMode_ == 2) {
        desiredPos = glm::vec3(car_.x - fwd.x * 20.0f, 34.0f, car_.z - fwd.z * 20.0f);
        target = glm::vec3(car_.x, 1.0f, car_.z);
    } else {
        desiredPos = glm::vec3(car_.x - fwd.x * camDist_, carGroundY_ + 5.6f + camDist_ * 0.08f, car_.z - fwd.z * camDist_);
        target = glm::vec3(car_.x + fwd.x * 5.0f, carGroundY_ + 1.6f, car_.z + fwd.z * 5.0f);
    }

    if (!camInitialized_ || dt <= 0.0) {
        smoothCamPos_ = desiredPos;
        camInitialized_ = true;
    } else {
        const float alpha = 1.0f - std::exp(-static_cast<float>(dt) * 8.0f);
        smoothCamPos_ = smoothCamPos_ + (desiredPos - smoothCamPos_) * alpha;
    }

    const glm::vec3 d = target - smoothCamPos_;
    const float hDist = std::sqrt(d.x * d.x + d.z * d.z);
    const float pitchDeg = std::atan2(d.y, std::max(hDist, 0.01f)) * 180.0f / PI_F;
    const float yawDeg = std::atan2(-d.x, -d.z) * 180.0f / PI_F;
    camTc->transform.position = smoothCamPos_;
    camTc->transform.rotation = glm::vec3(pitchDeg, yawDeg, 0.0f);
}

void CityApplication::updateSky(const glm::vec3& camPos) {
    if (auto* skyTc = ecs::getComponentPtr<Transform3DComp>(scene_.get(), skyEntity_)) {
        skyTc->transform.position = glm::vec3(camPos.x, 0.0f, camPos.z);
    }
}

void CityApplication::setUnlitColor(Entity e, const glm::vec4& color) {
    if (auto* d = ecs::getComponentPtr<Drawable3DFlag>(scene_.get(), e)) {
        auto it = d->material.passRecipeMap.find("frag_params");
        if (it != d->material.passRecipeMap.end()) {
            auto params = std::any_cast<std::array<float, 16>>(it->second);
            params[0] = color.r; params[1] = color.g; params[2] = color.b; params[3] = color.a;
            it->second = params;
        }
    }
}

void CityApplication::updateBeacon() {
    const city::Vec2 t = mission_.activeTarget();
    const glm::vec4 col = mission_.carrying ? glm::vec4(0.22f, 1.0f, 0.50f, 1.0f) : glm::vec4(1.0f, 0.54f, 0.12f, 1.0f);
    if (auto* tc = ecs::getComponentPtr<Transform3DComp>(scene_.get(), beaconPillar_)) {
        tc->transform.position = glm::vec3(t.x, 0.0f, t.z);
    }
    if (auto* tc = ecs::getComponentPtr<Transform3DComp>(scene_.get(), beaconRing_)) {
        tc->transform.position = glm::vec3(t.x, city::groundHeightAtCity(t.x, t.z) + 0.06f, t.z);
    }
    if (auto* tc = ecs::getComponentPtr<Transform3DComp>(scene_.get(), beaconMarker_)) {
        tc->transform.position = glm::vec3(t.x, 3.8f + static_cast<float>(std::sin(totalTime_ * 3.0)) * 0.5f, t.z);
        tc->transform.rotation = glm::vec3(0.0f, static_cast<float>(totalTime_ * 85.0), 0.0f);
    }
    setUnlitColor(beaconPillar_, col);
    setUnlitColor(beaconRing_, col);
    setUnlitColor(beaconMarker_, col * 1.15f);
}

void CityApplication::setLabelText(Entity e, const std::string& text) {
    if (auto* lbl = ecs::getComponentPtr<TextLabelComp>(scene_.get(), e)) {
        if (lbl->text != text) lbl->text = text;
    }
}

void CityApplication::setLabelLeft(Entity e, const std::string& text, float leftPx, float centerYPx, int fontSize) {
    setLabelText(e, text);
    if (auto* tc = ecs::getComponentPtr<Transform2DComp>(scene_.get(), e)) {
        tc->transform.position = hudWorldPos(leftPx + approxTextWidth(text, fontSize) * 0.5f, centerYPx);
    }
}

void CityApplication::setLabelColor(Entity e, SDL_Color color) {
    if (auto* lbl = ecs::getComponentPtr<TextLabelComp>(scene_.get(), e)) {
        if (lbl->color.r != color.r || lbl->color.g != color.g || lbl->color.b != color.b || lbl->color.a != color.a) {
            lbl->color = color;
        }
    }
}

void CityApplication::setLabelVisible(Entity e, bool visible) {
    setEntityEnabled(e, visible);
}

void CityApplication::setEntityEnabled(Entity e, bool enabled) {
    if (!ecs::isEntityAlive(scene_.get(), e)) return;
    const auto* en = ecs::getComponentPtr<ecs::Enabled>(scene_.get(), e);
    if (en == nullptr || en->value != enabled) {
        ecs::setComponent<ecs::Enabled>(scene_.get(), e, ecs::Enabled{enabled});
    }
}

void CityApplication::setToast(const std::string& text, float duration) {
    toastText_ = text;
    toastTimer_ = duration;
}


void CityApplication::teleportToShowcaseDoor() {
    if (showcaseBuildingUid_ == 0) return;
    for (LoadedChunk* ch : loadedChunks_) {
        for (auto& lb : ch->buildings) {
            if (lb.data->uid != showcaseBuildingUid_ || lb.data->exteriorDoorPoints.empty()) continue;
            // 找到离建筑正面最近的 exter DoorPoints[0]（localToWorld(CORR_W/2, id+1.5)）
            // 正门外沿朝走廊中心的方向
            float cxIn, czIn;
            lb.data->localToWorld(city::CORR_W * 0.5f, lb.data->id - 1.5f, cxIn, czIn);
            const float dx = cxIn - showcaseFrontDoor_.x, dz = czIn - showcaseFrontDoor_.y;
            const float len = std::sqrt(dx * dx + dz * dz);
            if (len < 1e-3f) return;
            showcaseInward_ = glm::vec2(dx / len, dz / len);
            walker_.x = showcaseFrontDoor_.x - showcaseInward_.x * 6.0f;
            walker_.z = showcaseFrontDoor_.y - showcaseInward_.y * 6.0f;
            walker_.y = city::groundHeightAtCity(walker_.x, walker_.z);
            walker_.vy = 0.0f;
            walker_.grounded = true;
            onFoot_ = true;
            noteOpen_ = false;
            mouseLocked_ = false;
            if (window_) SDL_SetWindowRelativeMouseMode(window_, false);
            walkYawDeg_ = wrapDeg(std::atan2(-dx, -dz) * 180.0f / PI_F);
            walkPitchDeg_ = -2.0f;
            camInitialized_ = false;
            refreshWalkCollisionCache(true);
            pushWalkerOutOfCar();
            closeNote();
            setToast("薄荷楼正门 · 抬头看「薄荷楼」牌匾，按 W 直行进门（小地图绿金点）", 4.8f);
            return;
        }
    }
}

void CityApplication::syncShowcaseParticleEffects() {
    if (particleSystem_ == nullptr) return;
    if (powerStripParticleEmitter_ != 0 && !ecs::isEntityAlive(scene_.get(), powerStripParticleEmitter_)) {
        powerStripParticleEmitter_ = 0;
    }

    const city::PlacedPrefab* strip = nullptr;
    const auto placedIt = showcasePlacedByUid_.find(showcaseBuildingUid_);
    if (placedIt != showcasePlacedByUid_.end()) {
        for (const auto& placed : placedIt->second) {
            if (placed.prefabName == "power_strip_sparking") {
                strip = &placed;
                break;
            }
        }
    }
    if (strip == nullptr) {
        if (powerStripParticleEmitter_ != 0) {
            ecs::setComponent<ecs::Enabled>(scene_.get(), powerStripParticleEmitter_, ecs::Enabled{false});
        }
        return;
    }

    if (powerStripParticleEmitter_ == 0) {
        powerStripParticleEmitter_ = ecs::createEntity(scene_.get());
        ecs::setComponent<ecs::Enabled>(scene_.get(), powerStripParticleEmitter_, ecs::Enabled{true});
        ecs::setComponent<Transform3DComp>(scene_.get(), powerStripParticleEmitter_, Transform3DComp{});
        Particle3DEmitterComp fx;
        fx.capacity = 160;
        fx.emissionRate = 42.0f;
        fx.lifetimeMin = 0.45f;
        fx.lifetimeMax = 0.95f;
        fx.velocityMin = {-0.8f, 1.2f, -0.8f};
        fx.velocityMax = {0.8f, 2.8f, 0.8f};
        fx.gravity = {0.0f, -4.5f, 0.0f};
        fx.sizeStart = 0.13f;
        fx.sizeEnd = 0.025f;
        fx.colorStart = {1.0f, 0.95f, 0.55f, 1.0f};
        fx.colorEnd = {1.0f, 0.12f, 0.01f, 0.0f};
        fx.seed = 20261228u;
        ecs::setComponent<Particle3DEmitterComp>(scene_.get(), powerStripParticleEmitter_, fx);
        ecs::setComponent<Drawable3DFlag>(scene_.get(), powerStripParticleEmitter_, Drawable3DFlag{unlitMat_, {}});
    }

    float sparkX = 0.0f, sparkZ = 0.0f;
    city::rotateXZ(0.0f, 0.16f, strip->worldYawDeg, sparkX, sparkZ);
    if (auto* transform = ecs::getComponentPtr<Transform3DComp>(scene_.get(), powerStripParticleEmitter_)) {
        // 与预制体注释中的插孔前上方锚点一致，避开外壳深度遮挡。
        transform->transform.position = {strip->worldOriginX + sparkX, strip->baseY + 0.16f,
                                         strip->worldOriginZ + sparkZ};
    }
    ecs::setComponent<ecs::Enabled>(scene_.get(), powerStripParticleEmitter_, ecs::Enabled{true});
}

bool CityApplication::reloadShowcaseFromJson(std::string& msg) {
    if (!hasShowcaseBaseBuilding_ || showcaseBuildingUid_ == 0 || !prefabRuntime_) {
        throw std::runtime_error("薄荷楼基底或预制体运行时未就绪");
    }
    // 1) 先在临时对象里完成全部解析与静态审计（越界/互穿/门洞净空/房间通路）。失败直接抛异常，旧现场完全不动。
    city::PrefabLibrary candidateLib;
    candidateLib.loadFromDirectory("assets/prefabs");
    const city::PrefabScene sc = city::PrefabScene::loadFromFile("assets/scenes/mint_house.json", candidateLib);
    city::BuildingInstance rebuilt = showcaseBaseBuilding_;
    std::vector<city::PlacedPrefab> placed = city::applyPrefabSceneToBuilding(rebuilt, candidateLib, sc);

    // 2) 原子提交：先销毁旧 ECS 实例并解绑 placement 指针，再替换库/摆放/房间名，最后同步楼栋碰撞盒与缓存。
    prefabRuntime_->unloadBuilding(showcaseBuildingUid_);
    prefabLib_ = std::move(candidateLib); // std::map 移动转移节点，placed 内 PrefabDef* 地址保持不变
    showcasePlacedByUid_[showcaseBuildingUid_] = std::move(placed);
    syncShowcaseParticleEffects();
    showcaseRoomTitles_.clear();
    for (const auto& kv : sc.roomTitles) showcaseRoomTitles_[kv.first] = kv.second;

    for (auto& sec : townPlan_.sectors) {
        for (auto& sb : sec.buildings) {
            if (sb.uid == showcaseBuildingUid_) sb = rebuilt; // 原地赋值，lb.data 指针指向地址不变
        }
    }
    for (LoadedChunk* ch : loadedChunks_) {
        for (auto& lb : ch->buildings) {
            if (lb.data->uid != showcaseBuildingUid_) continue;
            lb.prefabs = &showcasePlacedByUid_[showcaseBuildingUid_];
            if (lb.interiorEnabled) prefabRuntime_->spawnBuilding(showcaseBuildingUid_, *lb.prefabs);
        }
    }
    refreshWalkCollisionCache(true);
    visitedRooms_.clear();

    msg = "F5 热重载成功：预制体 " + std::to_string(prefabLib_.defs.size()) +
          " 种、摆放 " + std::to_string(showcasePlacedByUid_[showcaseBuildingUid_].size()) + " 个，审计全部通过";
    std::printf("[CityBlock][HotReload] %s\n", msg.c_str());
    std::fflush(stdout);
    return true;
}

void CityApplication::setupDevToolPlugin() {
    devTool_ = std::make_unique<devtool::DevTool>();
    devtool::Config cfg;
    cfg.outputDir = citycfg::DEVTOOL_OUTPUT_DIR;
    cfg.hotReloadKey = SDL_SCANCODE_F5;
    cfg.feedbackKey = SDL_SCANCODE_F8;
    cfg.nearbyRadius = citycfg::DEVTOOL_NEARBY_RADIUS;
    cfg.nearbyMaxCount = citycfg::DEVTOOL_NEARBY_MAX_COUNT;
    cfg.captureScreenshot = true;
    cfg.excludeNamePrefixes = {"part:", "light:"}; // 附近列表只留 prefab 实例根实体，直接对应 JSON 里的实例
    devTool_->configure(cfg);

    devTool_->setHotReloadHandler([this](std::string& msg) { return reloadShowcaseFromJson(msg); });
    devTool_->setFeedbackContextProvider([this]() {
        devtool::FeedbackContext c;
        if (onFoot_) {
            c.position = {walker_.x, walker_.y, walker_.z};
            c.yawDeg = walkYawDeg_;
            c.pitchDeg = walkPitchDeg_;
        } else {
            c.position = {car_.x, city::ROAD_Y, car_.z};
            c.yawDeg = car_.yawDeg;
        }
        if (auto* lbl = ecs::getComponentPtr<TextLabelComp>(scene_.get(), titleLabel_)) c.areaTitle = lbl->text;
        if (interactLabel_ != 0 && ecs::isEntityAlive(scene_.get(), interactLabel_)) {
            const auto* en = ecs::getComponentPtr<ecs::Enabled>(scene_.get(), interactLabel_);
            if (en != nullptr && en->value) {
                if (const auto* il = ecs::getComponentPtr<TextLabelComp>(scene_.get(), interactLabel_)) {
                    c.interactHint = il->text;
                }
            }
        }
        if (noteOpen_) c.note = "正在看纸条：" + noteOpenTitle_;
        else c.note = onFoot_ ? "步行模式" : "驾驶模式";
        return c;
    });
    devTool_->setNoticeHandler([this](const std::string& s) { setToast(s, 4.0f); });
}

void CityApplication::closeNote() {
    noteOpen_ = false;
    noteOpenTitle_.clear();
    noteOpenText_.clear();
}

glm::vec3 CityApplication::walkerEyePosition() const {
    return {walker_.x, walker_.y + 1.60f, walker_.z};
}

glm::vec3 CityApplication::walkerViewForward() const {
    const float yaw = walkYawDeg_ * PI_F / 180.0f;
    const float pitch = walkPitchDeg_ * PI_F / 180.0f;
    const float horizontal = std::cos(pitch);
    return {-std::sin(yaw) * horizontal, std::sin(pitch), -std::cos(yaw) * horizontal};
}

void CityApplication::tryToggleGrab() {
    if (!onFoot_ || !prefabRuntime_) return;
    const bool wasHolding = prefabRuntime_->isHoldingItem();
    refreshWalkCollisionCache(false);
    if (prefabRuntime_->toggleGrab(walkerEyePosition(), walkerViewForward(), walkBlockerCache_)) {
        setToast(wasHolding ? "已放下物品，恢复重力与碰撞" : "已拿起物品：移动视角调整位置，左键放下", 2.2f);
    } else {
        setToast("准星附近没有可拿取的松散物品", 1.5f);
    }
}

void CityApplication::tryInteract() {
    if (noteOpen_) {
        closeNote();
        return;
    }
    if (!onFoot_ || charInspectMode_ || !prefabRuntime_) return;
    std::string prompt;
    refreshWalkCollisionCache(false);
    const auto target = prefabRuntime_->findBestTarget(walkerEyePosition(), walkerViewForward(),
                                                        walkBlockerCache_, prompt);
    if (!target) {
        setToast("附近没有可交互的家具或门（走近并面向目标）", 1.6f);
        return;
    }
    const PrefabInteractOutcome out = prefabRuntime_->trigger(*target);
    if (!out.used) return;
    if (particleSystem_ != nullptr && interactionParticleEmitter_ != 0) {
        if (auto* transform = ecs::getComponentPtr<Transform3DComp>(scene_.get(), interactionParticleEmitter_)) {
            // 焦点位于家具包围盒中心；先移到面向玩家的一侧，避免粒子被目标自身网格遮住。
            const city::Vec3f origin = city::interactionEffectOrigin(
                {target->focus.x, target->focus.y, target->focus.z},
                {walker_.x, walker_.y + 1.50f, walker_.z}, target->placement->solidBoxes);
            transform->transform.position = {origin.x, origin.y, origin.z};
        }
        (void)particleSystem_->burst(interactionParticleEmitter_, 24);
    }
    if (!out.feedbackText.empty() && !out.hasNote) setToast(out.feedbackText, 3.4f);
    if (out.hasNote) {
        noteOpen_ = true;
        noteOpenTitle_ = out.noteTitle;
        noteOpenText_ = out.noteText;
        if (window_ && mouseLocked_) {
            mouseLocked_ = false;
            SDL_SetWindowRelativeMouseMode(window_, false);
        }
    }
}

void CityApplication::updateInteractAndRoomStoryHud() {
    curRoomStoryTitle_.clear();
    const bool showCrosshair = onFoot_ && mouseLocked_ && !noteOpen_ && !charInspectMode_;
    setLabelVisible(crosshairHorizontal_, showCrosshair);
    setLabelVisible(crosshairVertical_, showCrosshair);
    const bool showNote = noteOpen_ && onFoot_;
    setLabelVisible(notePanel_, showNote);
    setLabelVisible(noteTitleLabel_, showNote);
    setLabelVisible(noteBodyLabel_, showNote);
    setLabelVisible(noteHintLabel_, showNote);
    if (showNote) {
        setLabelLeft(noteTitleLabel_, noteOpenTitle_, 640.0f - approxTextWidth(noteOpenTitle_, 25) * 0.5f, 206.0f, 25);
        setLabelText(noteBodyLabel_, noteOpenText_);
        if (auto* ntc = ecs::getComponentPtr<Transform2DComp>(scene_.get(), noteBodyLabel_)) ntc->transform.position = hudWorldPos(640.0f, 330.0f);
        setLabelLeft(noteHintLabel_, "[E / Esc] 合上纸条继续探索", 640.0f - approxTextWidth("[E / Esc] 合上纸条继续探索", 17) * 0.5f, 526.0f, 17);
    }

    bool showPrompt = false;
    std::string promptText;
    if (onFoot_ && !charInspectMode_ && !noteOpen_ && prefabRuntime_) {
        refreshWalkCollisionCache(false);
        if (prefabRuntime_->isHoldingItem()) {
            showPrompt = true;
            promptText = "[左键] 放下手中物品";
        } else {
            const Entity grabbable = prefabRuntime_->findGrabbableTarget(
                walkerEyePosition(), walkerViewForward(), walkBlockerCache_);
            if (grabbable != 0) {
                showPrompt = true;
                promptText = "[左键] 拿起物品";
            } else {
                std::string p;
                const auto t = prefabRuntime_->findBestTarget(walkerEyePosition(), walkerViewForward(),
                                                               walkBlockerCache_, p);
                if (t) {
                    showPrompt = true;
                    promptText = "[E] " + p;
                }
            }
        }
    }
    setLabelVisible(interactPanel_, showPrompt);
    setLabelVisible(interactLabel_, showPrompt);
    if (showPrompt) {
        setLabelLeft(interactLabel_, promptText, 640.0f - approxTextWidth(promptText, 20) * 0.5f, 613.0f, 20);
    }

    // 展示楼内实时显示故事房名，首次踏入房间弹一次故事标题吐司
    if (!onFoot_) return;
    for (const LoadedChunk* ch : loadedChunks_) {
        for (const auto& lb : ch->buildings) {
            if (lb.data->uid != showcaseBuildingUid_ || !lb.interiorEnabled) continue;
            float lx, lz;
            lb.data->worldToLocal(walker_.x, walker_.z, lx, lz);
            if (lx < 0.2f || lx > lb.data->iw - 0.2f || lz < 0.2f || lz > lb.data->id - 0.2f) continue;
            const int m = std::clamp(static_cast<int>((walker_.y - city::INTERIOR_FLOOR_Y0 + 0.4f) / city::FLOOR_H), 0, lb.data->floors - 1);
            int roomIdx = -1;
            for (size_t ri = 0; ri < lb.data->roomsLocal.size(); ++ri) {
                const auto& rm = lb.data->roomsLocal[ri];
                if (lx >= rm.x0 && lx <= rm.x1 && lz >= rm.z0 && lz <= rm.z1) { roomIdx = static_cast<int>(ri); break; }
            }
            const std::string key = std::to_string(m) + ":" + std::to_string(roomIdx);
            const auto itT = showcaseRoomTitles_.find(key);
            const std::string roomName = (itT != showcaseRoomTitles_.end()) ? itT->second : (roomIdx < 0 ? "公共走廊" : "");
            if (!roomName.empty()) {
                curRoomStoryTitle_ = "薄荷楼 · " + roomName;
                if (roomIdx >= 0 && visitedRooms_.insert(key).second && toastTimer_ <= 0.5f) {
                    setToast("走进「" + roomName + "」", 3.4f);
                }
            }
            return;
        }
    }
    // 薄荷楼门外 16m 内（未进楼时）也明确亮出薄荷楼标识
    if (curRoomStoryTitle_.empty() && showcaseBuildingUid_ != 0) {
        const float ddx = walker_.x - showcaseFrontDoor_.x, ddz = walker_.z - showcaseFrontDoor_.y;
        if (ddx * ddx + ddz * ddz < 16.0f * 16.0f) curRoomStoryTitle_ = "薄荷楼 · 正门";
    }
}

void CityApplication::updateHud() {
    updateInteractAndRoomStoryHud();
    setLabelVisible(debugPanel_, debugHudVisible_);
    for (Entity lbl : debugLabels_) setLabelVisible(lbl, debugHudVisible_);

    const std::string moneyStr ="收入 " + std::to_string(mission_.money) + " 元  |  已送 " + std::to_string(mission_.deliveredCount) + " 单";
    setLabelLeft(moneyLabel_, moneyStr, 32.0f, 78.0f, 21);

    const glm::vec2 actorPos = activeActorXZ();
    const city::Vec2 t = mission_.activeTarget();
    const float dx = t.x - actorPos.x, dz = t.z - actorPos.y;
    const float dist = std::sqrt(dx * dx + dz * dz);
    const float yaw = onFoot_ ? walkYawDeg_ : car_.yawDeg;
    const std::string dir = relativeDirectionLabel(yaw, dx, dz);
    char buf[128];
    std::snprintf(buf, sizeof(buf), "剩余 %ds · 目标在%s %.0fm",
                  static_cast<int>(std::max(0.0f, mission_.timeLeft)), dir.c_str(), dist);
    setLabelLeft(taskLabel_, mission_.carrying ? "目标：送往绿色光柱" : "目标：前往橙色光柱取货", 32.0f, 112.0f, 20);
    setLabelColor(taskLabel_, mission_.carrying ? C(130, 255, 170) : C(255, 178, 96));
    setLabelLeft(distLabel_, std::string(buf), 32.0f, 144.0f, 19);
    setLabelColor(distLabel_, mission_.timeLeft < 20.0f ? C(255, 120, 110) : C(210, 222, 236));

    if (charInspectMode_) {
        setLabelLeft(titleLabel_, "角色近景观赏 · 二次元少女", 32.0f, 40.0f, 23);
        setLabelLeft(locLabel_, "环绕查看画风契合度 · 高度 1.62m", 32.0f, 178.0f, 18);
        setLabelVisible(hudSpeedPanel_, false);
        setLabelVisible(speedLabel_, false);
        setLabelText(hintLabel_, "←→ 环绕视角   ↑↓ 拉近拉远   再按 G 返回街区");
        if (auto* tc = ecs::getComponentPtr<Transform2DComp>(scene_.get(), hintLabel_)) {
            tc->transform.position = hudWorldPos(640.0f, 688.0f);
        }
        setLabelVisible(hudHelpPanel_, helpVisible_);
        setLabelVisible(helpLabel_, helpVisible_);
        const bool showToastC = toastTimer_ > 0.0f;
        setLabelVisible(hudToastPanel_, showToastC);
        setLabelVisible(toastLabel_, showToastC);
        if (showToastC) {
            setLabelText(toastLabel_, toastText_);
            const float pw = std::min(1140.0f, approxTextWidth(toastText_, 19) * 1.12f + 56.0f);
            if (auto* pc = ecs::getComponentPtr<Transform2DComp>(scene_.get(), hudToastPanel_)) {
                pc->transform.position = hudWorldPos(640.0f, 556.0f);
                pc->transform.scale = glm::vec2(pw, 40.0f);
            }
            if (auto* tc = ecs::getComponentPtr<Transform2DComp>(scene_.get(), toastLabel_)) {
                tc->transform.position = hudWorldPos(640.0f, 556.0f);
            }
        }
        return;
    }

    if (!onFoot_) {
        setLabelLeft(titleLabel_, "夕坂街区 · 开放快递", 32.0f, 40.0f, 23);
        const float dCar = 0.0f;
        (void)dCar;
        setLabelLeft(locLabel_, "驾驶中 · " + std::string(cityAssets_.districtName(car_.x, car_.z)) + " · 按 F 下车",
                     32.0f, 178.0f, 18);
        setLabelVisible(hudSpeedPanel_, true);
        setLabelVisible(speedLabel_, true);
        const int kmh = static_cast<int>(std::round(std::fabs(car_.speed) * 3.6f));
        setLabelText(speedLabel_, std::to_string(kmh) + " km/h");
        if (auto* tc = ecs::getComponentPtr<Transform2DComp>(scene_.get(), speedLabel_)) {
            tc->transform.position = hudWorldPos(1155.0f, 58.0f);
        }
        setLabelText(hintLabel_, "W/↑油门  S/↓刹车倒车  A D 转向  Space手刹  V视角  滚轮调距  F下车  R复位  H说明  Esc退出");
        if (auto* tc = ecs::getComponentPtr<Transform2DComp>(scene_.get(), hintLabel_)) {
            tc->transform.position = hudWorldPos(640.0f, 688.0f);
        }
    } else {
        setLabelLeft(titleLabel_, curRoomStoryTitle_.empty() ? std::string("步行探索 · 自由进入建筑") : curRoomStoryTitle_, 32.0f, 40.0f, curRoomStoryTitle_.empty() ? 23 : 19);
        std::string loc = std::string(cityAssets_.districtName(walker_.x, walker_.z)) + "（户外）";
        int storeyNum = 0;
        bool found = false;
        for (const LoadedChunk* ch : loadedChunks_) {
            for (const auto& lb : ch->buildings) {
                const auto& fp = lb.data->footprint;
                if (walker_.x > fp.minX + 0.2f && walker_.x < fp.maxX - 0.2f &&
                    walker_.z > fp.minZ + 0.2f && walker_.z < fp.maxZ - 0.2f && walker_.y > 0.05f) {
                    storeyNum = std::clamp(static_cast<int>((walker_.y - city::INTERIOR_FLOOR_Y0 + 0.5f) / city::FLOOR_H), 0, lb.data->floors - 1) + 1;
                    loc = (lb.data->uid == showcaseBuildingUid_)
                        ? ("薄荷楼 · " + std::to_string(storeyNum) + "F")
                        : (std::string(city::buildingKindName(lb.data->groundKind)) + "内 · " + std::to_string(storeyNum) + "F");
                    found = true;
                    break;
                }
            }
            if (found) break;
        }
        const float dCar = std::sqrt((walker_.x - car_.x) * (walker_.x - car_.x) + (walker_.z - car_.z) * (walker_.z - car_.z));
        setLabelLeft(locLabel_, loc + " · 距车 " + std::to_string(static_cast<int>(dCar)) + "m（F上车/T回车）", 32.0f, 178.0f, 18);
        setLabelVisible(hudSpeedPanel_, true);
        setLabelVisible(speedLabel_, true);
        setLabelText(speedLabel_, "步行");
        if (auto* tc = ecs::getComponentPtr<Transform2DComp>(scene_.get(), speedLabel_)) {
            tc->transform.position = hudWorldPos(1155.0f, 58.0f);
        }
        setLabelText(hintLabel_, std::string("WASD  ") + (mouseLocked_ ? "鼠标转向" : "←→转向") + "  E家具  左键拿/放  B薄荷楼  Space跳  F上车");
        if (auto* tc = ecs::getComponentPtr<Transform2DComp>(scene_.get(), hintLabel_)) {
            tc->transform.position = hudWorldPos(640.0f, 688.0f);
        }
    }

    const bool showToast = toastTimer_ > 0.0f;
    setLabelVisible(hudToastPanel_, showToast);
    setLabelVisible(toastLabel_, showToast);
    if (showToast) {
        setLabelText(toastLabel_, toastText_);
        const float pw = std::min(1140.0f, approxTextWidth(toastText_, 19) * 1.12f + 56.0f);
        if (auto* pc = ecs::getComponentPtr<Transform2DComp>(scene_.get(), hudToastPanel_)) {
            pc->transform.position = hudWorldPos(640.0f, 556.0f);
            pc->transform.scale = glm::vec2(pw, 40.0f);
        }
        if (auto* tc = ecs::getComponentPtr<Transform2DComp>(scene_.get(), toastLabel_)) {
            tc->transform.position = hudWorldPos(640.0f, 556.0f);
        }
    }
    setLabelVisible(hudHelpPanel_, helpVisible_);
    setLabelVisible(helpLabel_, helpVisible_);
}

void CityApplication::updateMinimap() {
    const glm::vec2 focus = activeActorXZ();
    const float scale = 0.78f; // 像素/米，192px 视野覆盖约 ±123m（约两个街区跨度，主题街区轮廓清晰可读）
    const float mapLeft = 16.0f, mapTop = 210.0f, mapRight = 208.0f, mapBottom = 402.0f;
    const float centerPxX = 112.0f, centerPxY = 306.0f;
    size_t slot = 0;

    auto emit = [&](float cxPx, float cyPx, float wPx, float hPx, float r, float g, float b, float a, bool clip = true) {
        if (slot >= minimapPool_.size()) return;
        if (clip) {
            const float x0 = std::max(cxPx - wPx * 0.5f, mapLeft);
            const float x1 = std::min(cxPx + wPx * 0.5f, mapRight);
            const float y0 = std::max(cyPx - hPx * 0.5f, mapTop);
            const float y1 = std::min(cyPx + hPx * 0.5f, mapBottom);
            if (x1 - x0 < 0.6f || y1 - y0 < 0.6f) return;
            wPx = x1 - x0; hPx = y1 - y0;
            cxPx = (x0 + x1) * 0.5f; cyPx = (y0 + y1) * 0.5f;
        }
        ecs2d::applyQuad2D(scene_.get(), minimapPool_[slot], nullptr,
                           glm::vec4(-wPx * 0.5f, -hPx * 0.5f, wPx, hPx), glm::vec4(0, 0, 1, 1),
                           hudWorldPos(cxPx, cyPx), 0.0f, glm::vec4(r, g, b, a), static_cast<int>(30 + slot), true);
        ++slot;
    };

    // 道路条带（世界 k*PITCH 的 18m 宽马路，固定城只有 k = -2..2 共 5×5 条路）
    const int kxMin = std::max(citycfg::ROAD_GRID_MIN, static_cast<int>(std::floor((focus.x - citycfg::MINIMAP_VIEW_HALF_SPAN) / city::CHUNK_PITCH)));
    const int kxMax = std::min(citycfg::ROAD_GRID_MAX, static_cast<int>(std::floor((focus.x + citycfg::MINIMAP_VIEW_HALF_SPAN) / city::CHUNK_PITCH)));
    const int kzMin = std::max(citycfg::ROAD_GRID_MIN, static_cast<int>(std::floor((focus.y - citycfg::MINIMAP_VIEW_HALF_SPAN) / city::CHUNK_PITCH)));
    const int kzMax = std::min(citycfg::ROAD_GRID_MAX, static_cast<int>(std::floor((focus.y + citycfg::MINIMAP_VIEW_HALF_SPAN) / city::CHUNK_PITCH)));
    for (int k = kxMin; k <= kxMax; ++k) {
        const float sx = centerPxX + (k * city::CHUNK_PITCH - focus.x) * scale;
        emit(sx, centerPxY, city::ROAD_HALF_WIDTH * 2.0f * scale, 192.0f, 0.42f, 0.46f, 0.53f, 1.0f);
    }
    for (int k = kzMin; k <= kzMax; ++k) {
        const float sy = centerPxY + (k * city::CHUNK_PITCH - focus.y) * scale;
        emit(centerPxX, sy, 192.0f, city::ROAD_HALF_WIDTH * 2.0f * scale, 0.42f, 0.46f, 0.53f, 1.0f);
    }

    // 已加载区块内的楼块外轮廓（暖棕填充，和冷灰道路明确区分）
    for (const LoadedChunk* ch : loadedChunks_) {
        if (distToLoadedChunk(*ch, focus.x, focus.y) > citycfg::MINIMAP_VIEW_HALF_SPAN + 80.0f) continue;
        for (const auto& lb : ch->buildings) {
            const auto& fp = lb.data->footprint;
            const float mx = centerPxX + ((fp.minX + fp.maxX) * 0.5f - focus.x) * scale;
            const float my = centerPxY + ((fp.minZ + fp.maxZ) * 0.5f - focus.y) * scale;
            const float w = (fp.maxX - fp.minX) * scale;
            const float h = (fp.maxZ - fp.minZ) * scale;
            if (mx + w * 0.5f < mapLeft || mx - w * 0.5f > mapRight || my + h * 0.5f < mapTop || my - h * 0.5f > mapBottom) continue;
            if (lb.interiorEnabled) emit(mx, my, w, h, 0.66f, 0.51f, 0.36f, 1.0f);
            else emit(mx, my, w, h, 0.45f, 0.36f, 0.28f, 1.0f);
        }
    }

    // 任务目标光柱标记（超出小地图范围时夹在边缘指示方向）
    {
        const city::Vec2 t = mission_.activeTarget();
        float mx = centerPxX + (t.x - focus.x) * scale;
        float my = centerPxY + (t.z - focus.y) * scale;
        mx = std::clamp(mx, mapLeft + 5.0f, mapRight - 5.0f);
        my = std::clamp(my, mapTop + 5.0f, mapBottom - 5.0f);
        if (mission_.carrying) emit(mx, my, 8.0f, 8.0f, 0.25f, 1.0f, 0.45f, 1.0f, false);
        else emit(mx, my, 8.0f, 8.0f, 1.0f, 0.55f, 0.12f, 1.0f, false);
    }

    // 步行时画出停放的自己的车位置（青色点）
    if (onFoot_) {
        const float mx = std::clamp(centerPxX + (car_.x - focus.x) * scale, mapLeft + 4.0f, mapRight - 4.0f);
        const float my = std::clamp(centerPxY + (car_.z - focus.y) * scale, mapTop + 4.0f, mapBottom - 4.0f);
        emit(mx, my, 6.0f, 6.0f, 0.2f, 0.85f, 0.95f, 1.0f, false);
    }

    // 薄荷楼专属绿金标记：在图内画实位，在图外贴边指示方向
    if (showcaseBuildingUid_ != 0) {
        const float mx = std::clamp(centerPxX + (showcaseCenterXZ_.x - focus.x) * scale, mapLeft + 7.0f, mapRight - 7.0f);
        const float my = std::clamp(centerPxY + (showcaseCenterXZ_.y - focus.y) * scale, mapTop + 7.0f, mapBottom - 7.0f);
        emit(mx, my, 11.0f, 11.0f, 1.0f, 0.86f, 0.32f, 1.0f, false);
        emit(mx, my, 7.5f, 7.5f, 0.38f, 0.95f, 0.84f, 1.0f, false);
    }

    for (size_t i = slot; i < minimapPool_.size(); ++i) setLabelVisible(minimapPool_[i], false);

    // 中心玩家朝向：黄色方身 + 前向亮黄鼻点（世界 x -> 屏幕 x、世界 z -> 屏幕向下 y，映射直观）
    if (minimapPool_.size() > slot + 1) {
        const float yaw = (onFoot_ ? walkYawDeg_ : car_.yawDeg) * PI_F / 180.0f;
        const glm::vec2 fwd(-std::sin(yaw), -std::cos(yaw));
        ecs2d::applyQuad2D(scene_.get(), minimapPool_[slot], nullptr,
                           glm::vec4(-3.0f, -3.0f, 6.0f, 6.0f), glm::vec4(0, 0, 1, 1),
                           hudWorldPos(centerPxX, centerPxY), 0.0f,
                           glm::vec4(1.0f, 0.86f, 0.2f, 1.0f), static_cast<int>(30 + slot), true);
        ecs2d::applyQuad2D(scene_.get(), minimapPool_[slot + 1], nullptr,
                           glm::vec4(-2.0f, -2.0f, 4.0f, 4.0f), glm::vec4(0, 0, 1, 1),
                           hudWorldPos(centerPxX + fwd.x * 5.6f, centerPxY + fwd.y * 5.6f), 0.0f,
                           glm::vec4(1.0f, 0.98f, 0.65f, 1.0f), static_cast<int>(31 + slot), true);
    }
}

void CityApplication::draw() {
    if (scene_) scene_->draw();
    if (!roadDiagRequested_ || renderSystem_ == nullptr) return;
    roadDiagRequested_ = false;
    int roadAlive = 0, gpuMissing = 0, gpuEmpty = 0;
    for (const LoadedChunk* ch : loadedChunks_) {
        if (ch->roadEntity == 0 || !ecs::isEntityAlive(scene_.get(), ch->roadEntity)) continue;
        ++roadAlive;
        const DrawableGPUMesh* gpu = renderSystem_->findDrawableMesh(ch->roadEntity);
        if (gpu == nullptr) ++gpuMissing;
        else if (gpu->vertexBuffer == nullptr || gpu->indexBuffer == nullptr || gpu->indexCount == 0) ++gpuEmpty;
    }
    std::printf("[RoadGpuDiag] 道路实体=%d GPU缓存缺失=%d GPU空网格=%d | 车辆=(%.3f,%.3f) 速度=%.3f\n",
                roadAlive, gpuMissing, gpuEmpty, car_.x, car_.z, car_.speed);
    std::fflush(stdout);
}
