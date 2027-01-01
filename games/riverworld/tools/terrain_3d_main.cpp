#define SDL_MAIN_USE_CALLBACKS 1

#include <iterator>
#include <deque>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3_ttf/SDL_ttf.h>

#include "core/Application.h"
#include "core/Context.hpp"
#include <glm/glm.hpp>
#include "ecs/BaseComponents.h"
#include "ecs/Util.h"
#include "ecs/util/TransformSceneUtil.h"
#include "ecs/Scene.h"
#include "ecs/comps/LightComponents.h"
#include "ecs/comps/RenderComponents.h"
#include "ecs/comps/TextComponents.h"
#include "ecs/systems/render-chain/SdlGpuRenderSystem.h"
#include "ecs/systems/render-chain/TextLabelSystem.h"
#include "ecs/systems/render-chain/Upload3DPass.h"
#include "input/InputState.h"
#include "transform/transform2d/Transform2D.h"
#include "transform/transform3d/Transform3D.h"

#include "../src/Config.h"
#include "../src/terrain/TerrainMap.h"
#include "../src/terrain/Vegetation.h"
#include "../src/terrain/WaterSurface.h"
#include "../src/settlement/VillageMesh.h"
#include "../src/settlement/VillageHistory.h"
#include "../src/world/MeshBuilder.h"

#if _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {

    constexpr float kPi = 3.14159265358979323846f;
    constexpr const char* kFontPath = "assets/font/1.ttf";
    const glm::vec3 kFogColor(0.64f, 0.78f, 0.89f); // 清屏天光色与雾色一致，远山无缝融进地平线

    Material makeTerrainFogMaterial() {
        Material m;
        m.passRecipeMap["shader_pipeline"] = std::string("3d_lambert_fog");
        std::array<float, 16> p{};
        p[0] = 1.0f; p[1] = 1.0f; p[2] = 1.0f; p[3] = 1.0f; // RGBA 叠色为白：完整保留顶点色
        p[8] = kFogColor.r; p[9] = kFogColor.g; p[10] = kFogColor.b;
        p[12] = rivercfg::TERRAIN_VIEW_FOG_START; p[13] = rivercfg::TERRAIN_VIEW_FOG_END;
        m.passRecipeMap["frag_params"] = p;
        return m;
    }

    // 参数布局对应 3d_water.frag.glsl：p0 浅水 rgb+alpha，p1 深水 rgb+alpha，p2 雾色 rgb+波纹强度，p3 雾起止/时间/水深满量程
    Material makeWaterMaterial(SDL_Surface* depthSurface, float depthEncodeRange) {
        Material m;
        m.passRecipeMap["shader_pipeline"] = std::string("3d_water");
        std::array<float, 16> p{};
        p[0] = 0.20f; p[1] = 0.52f; p[2] = 0.50f; p[3] = 0.38f;
        p[4] = 0.05f; p[5] = 0.26f; p[6] = 0.34f; p[7] = 0.88f;
        p[8] = kFogColor.r; p[9] = kFogColor.g; p[10] = kFogColor.b;
        p[11] = rivercfg::TERRAIN_VIEW_WATER_WAVE_STRENGTH;
        p[12] = rivercfg::TERRAIN_VIEW_FOG_START; p[13] = rivercfg::TERRAIN_VIEW_FOG_END;
        p[14] = 0.0f; // 动画时间（秒），tick 每帧推进
        p[15] = depthEncodeRange;
        m.passRecipeMap["frag_params"] = p;
        m.passRecipeMap["texture_surface"] = depthSurface;
        m.passRecipeMap["texture_revision"] = uint64_t(1); // 静态水深图：跳过每帧像素哈希
        return m;
    }

    Material makeMarkerMaterial() {
        Material m;
        m.passRecipeMap["shader_pipeline"] = std::string("3d_tex_lambert_fog"); // 48B 步长，surface 空走白图；带雾色一致
        std::array<float, 16> p{};
        p[0] = 1.0f; p[1] = 1.0f; p[2] = 1.0f; p[3] = 1.0f;
        p[8] = kFogColor.r; p[9] = kFogColor.g; p[10] = kFogColor.b;
        p[12] = rivercfg::TERRAIN_VIEW_FOG_START; p[13] = rivercfg::TERRAIN_VIEW_FOG_END;
        m.passRecipeMap["frag_params"] = p;
        return m;
    }

    float wrapYaw(float deg) {
        while (deg > 180.0f) deg -= 360.0f;
        while (deg < -180.0f) deg += 360.0f;
        return deg;
    }

    // 地形高度+坡度混合的低多边形自然配色（草地/林地/灌木/岩石/沙滩/雪线）
    glm::vec4 terrainVertexColor(float h, float slope, float waterLevel, float hashNoise) {
        const float above = h - waterLevel;
        glm::vec4 c;
        if (above < -0.1f) c = {0.46f, 0.43f, 0.32f, 1.0f};           // 河床沙土
        else if (above < 1.35f) c = {0.78f, 0.73f, 0.55f, 1.0f};      // 河岸浅滩沙色
        else if (slope < 4.5f && above <= 28.0f) {                    // 宜建平地草甸（细微色彩斑块）
            const float k = 0.5f + 0.5f * hashNoise;
            c = {0.36f + 0.13f * k, 0.61f + 0.09f * k, 0.25f + 0.06f * k, 1.0f};
        } else if (slope < 11.0f) c = {0.27f, 0.49f, 0.27f, 1.0f};    // 山坡林地深绿
        else if (slope < 20.0f) c = {0.43f, 0.48f, 0.29f, 1.0f};      // 灌木坡黄绿
        else c = {0.50f, 0.48f, 0.46f, 1.0f};                         // 裸岩灰

        // 海拔 105m 以上渐入雪顶高光
        if (above > 105.0f) {
            float t = std::clamp((above - 105.0f) / 42.0f, 0.0f, 1.0f);
            t = t * t * (3.0f - 2.0f * t);
            c = c + (glm::vec4(0.94f, 0.95f, 0.97f, 1.0f) - c) * t;
        }
        return c;
    }

    glm::vec4 tintColor(const glm::vec4& c, float k) {
        return {std::clamp(c.r * k, 0.0f, 1.0f), std::clamp(c.g * k, 0.0f, 1.0f),
                std::clamp(c.b * k, 0.0f, 1.0f), 1.0f};
    }

    // 所有植物共用现有低多边形零件，整片植被按地形区块合批；这里绝不逐棵创建实体。
    void addVegetationPoint(MeshBuilder& mb, const riverworld::terrain::VegetationPoint& p) {
        const bool isTree = p.kind == riverworld::terrain::VegetationKind::Broadleaf || p.kind == riverworld::terrain::VegetationKind::Pine;
        const float s = p.scale * (isTree ? 1.55f : 1.0f); // 自然林树高约 12~22m，而非行道树尺度
        const float v = static_cast<float>((p.variation >> 8) & 255u) / 255.0f;
        const glm::vec3 base(p.x, p.y, p.z);
        const glm::vec4 trunk = tintColor({0.34f, 0.24f, 0.15f, 1.0f}, 0.85f + 0.28f * v);

        if (p.kind == riverworld::terrain::VegetationKind::Pine) {
            const glm::vec4 leaf = tintColor({0.15f, 0.34f, 0.25f, 1.0f}, 0.82f + 0.34f * v);
            mb.addBox(base + glm::vec3(0, 1.25f * s, 0), {0.30f * s, 2.50f * s, 0.30f * s}, trunk);
            mb.addCylinder(base + glm::vec3(0, 1.15f * s, 0), 1.65f * s, 0.16f * s, 2.75f * s, 7, leaf, false);
            mb.addCylinder(base + glm::vec3(0, 3.10f * s, 0), 1.15f * s, 0.035f, 2.35f * s, 7, tintColor(leaf, 1.10f), true);
        } else if (p.kind == riverworld::terrain::VegetationKind::Broadleaf) {
            const glm::vec4 leaf = tintColor({0.24f, 0.46f, 0.22f, 1.0f}, 0.78f + 0.42f * v);
            mb.addBox(base + glm::vec3(0, 1.20f * s, 0), {0.34f * s, 2.40f * s, 0.34f * s}, trunk);
            mb.addCylinder(base + glm::vec3(0, 1.75f * s, 0), 0.85f * s, 1.70f * s, 1.05f * s, 8, tintColor(leaf, 0.92f), false);
            mb.addCylinder(base + glm::vec3(0, 2.80f * s, 0), 1.70f * s, 1.45f * s, 1.10f * s, 8, leaf, false);
            mb.addCylinder(base + glm::vec3(0, 3.90f * s, 0), 1.45f * s, 0.40f * s, 0.90f * s, 8, tintColor(leaf, 1.10f), true);
        } else if (p.kind == riverworld::terrain::VegetationKind::Shrub) {
            const glm::vec4 leaf = tintColor({0.38f, 0.50f, 0.23f, 1.0f}, 0.82f + 0.32f * v);
            mb.addCylinder(base + glm::vec3(0, 0.04f, 0), 0.48f * s, 0.90f * s, 0.48f * s, 6, leaf, false);
            mb.addCylinder(base + glm::vec3(0, 0.52f * s, 0), 0.90f * s, 0.18f * s, 0.55f * s, 6, tintColor(leaf, 1.08f), true);
        } else {
            const glm::vec4 leaf = tintColor({0.53f, 0.57f, 0.25f, 1.0f}, 0.82f + 0.32f * v);
            for (int k = 0; k < 5; ++k) {
                const float a = (static_cast<float>(k) * 1.2566f + v * 2.1f);
                const float ox = std::cos(a * 2.3f) * 0.24f * s;
                const float oz = std::sin(a * 1.7f) * 0.24f * s;
                const glm::vec3 side(std::cos(a) * 0.075f * s, 0, std::sin(a) * 0.075f * s);
                const glm::vec3 b = base + glm::vec3(ox, 0.02f, oz);
                const glm::vec3 tip = b + glm::vec3(0.18f * std::sin(a), (1.05f + 0.35f * v) * s, 0.18f * std::cos(a));
                mb.addQuad(b - side, b + side, tip + side * 0.20f, tip - side * 0.20f,
                           glm::vec3(-std::sin(a), 0.25f, std::cos(a)), leaf);
            }
        }
    }

    class Terrain3DApp {
    public:
        ecs::Scene* sceneRaw() const { return scene_.get(); }

        bool init(SDL_Window* window) {
            window_ = window;
            const auto t0 = std::chrono::steady_clock::now();

            riverworld::terrain::TerrainParams tp = riverworld::terrain::TerrainParams::makeDefault();
            tp.seed = rivercfg::TERRAIN_VIEW_SEED;
            tp.cellSize = rivercfg::TERRAIN_VIEW_CELL_SIZE;
            tmap_ = riverworld::terrain::generateTerrain(tp);
            const auto t1 = std::chrono::steady_clock::now();

            renderSys_ = std::make_unique<SdlGpuRenderSystem>();
            textSys_ = std::make_unique<TextLabelSystem>();
            scene_ = std::make_unique<ecs::Scene>();
            ecs::ExecutionOrders textOrd; textOrd.update_order = 10;
            ecs::addSystem(scene_.get(), textSys_.get(), textOrd);
            ecs::ExecutionOrders drawOrd; drawOrd.draw_order = 100;
            ecs::addSystem(scene_.get(), renderSys_.get(), drawOrd);

            // 平行光：暖阳 + 冷补光
            {
                const Entity sun = ecs::createEntity(scene_.get());
                ecs::setComponent<ecs::Enabled>(scene_.get(), sun, ecs::Enabled{true});
                DirectionalLightComp d{};
                d.direction = {-0.50f, -0.68f, -0.46f}; d.color = {1.0f, 0.92f, 0.80f}; d.intensity = 1.1f;
                ecs::setComponent<DirectionalLightComp>(scene_.get(), sun, d);

                const Entity fill = ecs::createEntity(scene_.get());
                ecs::setComponent<ecs::Enabled>(scene_.get(), fill, ecs::Enabled{true});
                DirectionalLightComp f{};
                f.direction = {0.55f, -0.45f, 0.52f}; f.color = {0.66f, 0.78f, 1.0f}; f.intensity = 0.42f;
                ecs::setComponent<DirectionalLightComp>(scene_.get(), fill, f);
            }

            // 地形按 8x8 = 64 区块建网格（28B ColorVertex3D 紧凑顶点流，管线片元求面法线呈利落低多边形切面）
            const Material terrainMat = makeTerrainFogMaterial();
            const int cells = tmap_.cols - 1;             // 768 格
            const int chunksPerSide = 8;
            const int cellsPerChunk = cells / chunksPerSide; // 96 格/块
            std::vector<ColorVertex3D> chunkVerts;
            chunkVerts.reserve(static_cast<size_t>(cellsPerChunk + 1) * (cellsPerChunk + 1));

            auto colorAtGrid = [&](int ix, int iz) {
                const size_t idx = static_cast<size_t>(iz * tmap_.cols + ix);
                const float h = tmap_.heights[idx];
                const float slope = tmap_.slopeDeg[idx];
                const float wx = tmap_.originX + ix * tmap_.params.cellSize;
                const float wz = tmap_.originZ + iz * tmap_.params.cellSize;
                const float hashN = std::sin(wx * 0.0137f + wz * 0.0179f) * std::cos(wx * 0.0071f - wz * 0.0113f);
                return terrainVertexColor(h, slope, tmap_.params.waterLevel, hashN);
            };

            size_t totalTris = 0;
            for (int cz = 0; cz < chunksPerSide; ++cz) {
                for (int cx = 0; cx < chunksPerSide; ++cx) {
                    chunkVerts.clear();
                    const int baseCellX = cx * cellsPerChunk, baseCellZ = cz * cellsPerChunk;
                    for (int dz = 0; dz <= cellsPerChunk; ++dz) {
                        for (int dx = 0; dx <= cellsPerChunk; ++dx) {
                            const int ix = baseCellX + dx, iz = baseCellZ + dz;
                            const float x = tmap_.originX + ix * tmap_.params.cellSize;
                            const float z = tmap_.originZ + iz * tmap_.params.cellSize;
                            chunkVerts.push_back({glm::vec3(x, tmap_.heights[static_cast<size_t>(iz * tmap_.cols + ix)], z),
                                                  colorAtGrid(ix, iz)});
                        }
                    }
                    Mesh mesh;
                    mesh.setPackedVertices(chunkVerts);
                    const int strideRow = cellsPerChunk + 1;
                    for (int dz = 0; dz < cellsPerChunk; ++dz) {
                        for (int dx = 0; dx < cellsPerChunk; ++dx) {
                            const int i00 = dz * strideRow + dx;
                            const int i10 = i00 + 1;
                            const int i01 = i00 + strideRow;
                            const int i11 = i01 + 1;
                            mesh.indices.emplace_back(i00, i01, i11); // +Y 朝上绕序
                            mesh.indices.emplace_back(i00, i11, i10);
                            totalTris += 2;
                        }
                    }
                    const Entity e = ecs::createEntity(scene_.get());
                    ecs::setComponent<ecs::Enabled>(scene_.get(), e, ecs::Enabled{true});
                    ecs::setComponent<Transform3DComp>(scene_.get(), e, Transform3DComp{});
                    ecs::setComponent<Drawable3DFlag>(scene_.get(), e, Drawable3DFlag{terrainMat, std::move(mesh)});
                }
            }
            const auto t2 = std::chrono::steady_clock::now();

            // 自然植被只生成一次；村落/集镇从冻结 JSON 读取，后续修改生成器不会改写历史。
            baseVegetation_ = riverworld::terrain::generateVegetation(tmap_, riverworld::terrain::VegetationParams::makeDefault());
            try {
                stagePlans_[1] = riverworld::village::loadVillagePlanJson("assets/history/stage_1_village.json");
                stagePlans_[2] = riverworld::village::loadVillagePlanJson("assets/history/stage_2_market_town.json");
                stagePlans_[3] = riverworld::village::loadVillagePlanJson("assets/history/stage_3_river_city.json");
            } catch (const std::exception& e) {
                std::cerr << "[History] " << e.what() << "；请先运行 RiverWorldSettlementExport 导出 assets/history。\n";
                return false;
            }
            rebuildStage(1);
            const auto tVegetation = std::chrono::steady_clock::now();

            // 水面层：3d_water 透明管线（波纹法线 + Fresnel 天空反射 + 深浅水色 + 岸滩薄泡沫 + 雾）。
            // 一整块世界坐标水平四边形（2 三角形），不透明地形先画并写深度，水上部分被地形遮挡；
            // 水深图来自真实地形网格，逐像素给出水深、浅水透光与岸线不透明度柔化，不靠几何切割河道。
            {
                const float wy = tmap_.params.waterLevel + rivercfg::TERRAIN_VIEW_WATER_LIFT;
                const float encodeRange = rivercfg::TERRAIN_VIEW_WATER_DEPTH_ENCODE_RANGE;
                const riverworld::terrain::WaterDepthField depthField = riverworld::terrain::buildWaterDepthField(tmap_, wy, encodeRange);
                waterDepthSurface_ = SDL_CreateSurface(depthField.width, depthField.height, SDL_PIXELFORMAT_RGBA32);
                if (waterDepthSurface_ == nullptr || waterDepthSurface_->pixels == nullptr) {
                    std::cerr << "创建水深贴图失败: " << SDL_GetError() << std::endl;
                    return false;
                }
                const size_t rowBytes = static_cast<size_t>(depthField.width) * 4u;
                for (int y = 0; y < depthField.height; ++y) {
                    std::memcpy(static_cast<uint8_t*>(waterDepthSurface_->pixels) + static_cast<size_t>(y) * static_cast<size_t>(waterDepthSurface_->pitch),
                                depthField.rgba.data() + static_cast<size_t>(y) * rowBytes, rowBytes);
                }

                auto gridPos = [&](int ix, int iz) {
                    return glm::vec3(tmap_.originX + static_cast<float>(ix) * tmap_.params.cellSize, wy,
                                     tmap_.originZ + static_cast<float>(iz) * tmap_.params.cellSize);
                };
                auto uvAt = [&](int ix, int iz) {
                    const riverworld::terrain::Vec2f uv = riverworld::terrain::waterDepthUvAtGrid(tmap_, ix, iz);
                    return glm::vec2(uv.x, uv.z);
                };
                const int maxX = tmap_.cols - 1, maxZ = tmap_.rows - 1;
                Mesh wm;
                std::vector<Vertex3D> wv = {
                    {gridPos(0, 0),      glm::vec4(1.0f), glm::vec3(0.0f, 1.0f, 0.0f), uvAt(0, 0)},
                    {gridPos(0, maxZ),   glm::vec4(1.0f), glm::vec3(0.0f, 1.0f, 0.0f), uvAt(0, maxZ)},
                    {gridPos(maxX, maxZ),glm::vec4(1.0f), glm::vec3(0.0f, 1.0f, 0.0f), uvAt(maxX, maxZ)},
                    {gridPos(maxX, 0),   glm::vec4(1.0f), glm::vec3(0.0f, 1.0f, 0.0f), uvAt(maxX, 0)},
                };
                wm.setPackedVertices(wv);
                wm.indices.emplace_back(0, 1, 2);
                wm.indices.emplace_back(0, 2, 3);

                Material waterMat = makeWaterMaterial(waterDepthSurface_, encodeRange);
                waterParams_ = std::any_cast<std::array<float, 16>>(waterMat.passRecipeMap.at("frag_params"));
                const Entity we = ecs::createEntity(scene_.get());
                ecs::setComponent<ecs::Enabled>(scene_.get(), we, ecs::Enabled{true});
                ecs::setComponent<Transform3DComp>(scene_.get(), we, Transform3DComp{});
                ecs::setComponent<Drawable3DFlag>(scene_.get(), we, Drawable3DFlag{waterMat, std::move(wm)});
                waterEntity_ = we;
            }

            // 推荐城址只保留在规划数据和 HUD 中，不再用巨型地标柱遮挡桥梁与两岸建筑。

            // 相机 + 2D HUD 相机
            camera_ = ecs::createEntity(scene_.get());
            ecs::setComponent<ecs::Enabled>(scene_.get(), camera_, ecs::Enabled{true});
            ecs::setComponent<Transform3DComp>(scene_.get(), camera_, Transform3DComp{});
            Camera3DComp cam{56.0f, 1280.0f / 720.0f,
                             rivercfg::TERRAIN_VIEW_NEAR_Z, rivercfg::TERRAIN_VIEW_FAR_Z, "swapchain"};
            cam.clearColor = glm::vec4(kFogColor, 1.0f);
            ecs::setComponent<Camera3DComp>(scene_.get(), camera_, cam);

            cam2d_ = ecs::createEntity(scene_.get());
            ecs::setComponent<ecs::Enabled>(scene_.get(), cam2d_, ecs::Enabled{true});
            ecs::setComponent<Transform2DComp>(scene_.get(), cam2d_, Transform2DComp{});
            ecs::setComponent<Camera2DComp>(scene_.get(), cam2d_, Camera2DComp{1280.0f, 720.0f, "swapchain"});

            infoLabel_ = addLabel("山河加载中...", 640.0f, 24.0f, 19, {255, 248, 220, 255}, 50);
            helpLabel_ = addLabel("WASD 移动 | 左键/方向键转视角 | Space/Ctrl 升降 | Tab 飞行/贴地 | 1/2/3 机位 | 4~7 时代 | V 水面开关 | Esc 退出",
                                  640.0f, 696.0f, 16, {232, 240, 246, 255}, 50);

            setPresetView(1);
            scene_->start();
            const auto t3 = std::chrono::steady_clock::now();
            std::printf("[Terrain3D] seed=%u 地形生成=%.0fms 64区块网格构建=%.0fms 植被生成与合批=%.0fms 场景启动=%.0fms | 地形三角面≈%zu | 水面y=%.1f\n",
                        tmap_.params.seed,
                        std::chrono::duration<double, std::milli>(t1 - t0).count(),
                        std::chrono::duration<double, std::milli>(t2 - t1).count(),
                        std::chrono::duration<double, std::milli>(tVegetation - t2).count(),
                        std::chrono::duration<double, std::milli>(t3 - tVegetation).count(),
                        totalTris, tmap_.params.waterLevel);
            std::printf("[History] stage_1 植被=%zu（阔叶=%zu 松树=%zu 灌木=%zu 芦苇丛=%zu）植被三角面≈%zu，合批区块<=64\n",
                        stageVegetationCount_, lastVegetationCounts_[0], lastVegetationCounts_[1], lastVegetationCounts_[2],
                        lastVegetationCounts_[3], stageVegetationTris_);
            std::printf("[History] stage_1 %s：房屋=%zu 道路段=%zu 农田=%zu 木桥=1 | 灰盒三角面≈%zu\n",
                        stagePlans_[1].stageName.c_str(), stagePlans_[1].houses.size(), stagePlans_[1].roads.size(),
                        stagePlans_[1].fields.size(), stageVillageTris_);
            std::printf("[Terrain3D] 推荐主城选址中心=(%.1f, %.1f) 边长1200m 平均宜建分=%.3f\n",
                        tmap_.recommendedSite.centerX, tmap_.recommendedSite.centerZ, tmap_.recommendedSite.meanBuildability);
            std::fflush(stdout);
            return true;
        }

        bool handleEvent(const SDL_Event& ev) {
            if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) {
                switch (ev.key.scancode) {
                    case SDL_SCANCODE_ESCAPE: return false;
                    case SDL_SCANCODE_TAB: flyMode_ = !flyMode_; break;
                    case SDL_SCANCODE_1: setPresetView(1); break;
                    case SDL_SCANCODE_2: setPresetView(2); break;
                    case SDL_SCANCODE_3: setPresetView(3); break;
                    case SDL_SCANCODE_4: setStage(0); break; // 自然山河
                    case SDL_SCANCODE_5: setStage(1); break; // 临河村落
                    case SDL_SCANCODE_6: setStage(2); break; // 河畔集镇
                    case SDL_SCANCODE_7: setStage(3); break; // 双岸集市镇
                    case SDL_SCANCODE_V:
                        waterVisible_ = !waterVisible_;
                        ecs::setComponent<ecs::Enabled>(scene_.get(), waterEntity_, ecs::Enabled{waterVisible_});
                        break;
                    default: break;
                }
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_LEFT) {
                dragging_ = true;
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP && ev.button.button == SDL_BUTTON_LEFT) {
                dragging_ = false;
            } else if (ev.type == SDL_EVENT_MOUSE_MOTION && dragging_) {
                yawDeg_ = wrapYaw(yawDeg_ - static_cast<float>(ev.motion.xrel) * 0.14f);
                pitchDeg_ = std::clamp(pitchDeg_ - static_cast<float>(ev.motion.yrel) * 0.12f, -85.0f, 85.0f);
            }
            return true;
        }

        void tick(double dt) {
            const float fdt = static_cast<float>(dt);
            // 显式推进材质时间参数（只改 frag_params，不碰 mesh.revision，不触发 GPU 网格重传）
            waterTimeSec_ += dt * static_cast<double>(rivercfg::TERRAIN_VIEW_WATER_FLOW_SPEED);
            if (auto* waterDrawable = ecs::getComponentPtr<Drawable3DFlag>(scene_.get(), waterEntity_)) {
                waterParams_[14] = static_cast<float>(waterTimeSec_);
                waterDrawable->material.passRecipeMap["frag_params"] = waterParams_;
            }
            // 键盘方向键调视角（不依赖鼠标也能转）
            if (InputState::isDown(SDL_SCANCODE_LEFT)) yawDeg_ = wrapYaw(yawDeg_ + 80.0f * fdt);
            if (InputState::isDown(SDL_SCANCODE_RIGHT)) yawDeg_ = wrapYaw(yawDeg_ - 80.0f * fdt);
            if (InputState::isDown(SDL_SCANCODE_UP)) pitchDeg_ = std::clamp(pitchDeg_ + 55.0f * fdt, -85.0f, 85.0f);
            if (InputState::isDown(SDL_SCANCODE_DOWN)) pitchDeg_ = std::clamp(pitchDeg_ - 55.0f * fdt, -85.0f, 85.0f);

            const float yr = yawDeg_ * kPi / 180.0f;
            const float pr = pitchDeg_ * kPi / 180.0f;
            // yaw 水平前向与右向（与 CityApplication 同约定：yaw=0 朝 -Z）
            const glm::vec3 fwdFlat(-std::sin(yr), 0.0f, -std::cos(yr));
            const glm::vec3 right(std::cos(yr), 0.0f, -std::sin(yr));
            // 视线方向（pitch<0 朝下看）
            const glm::vec3 lookDir = glm::normalize(glm::vec3(-std::sin(yr) * std::cos(pr), std::sin(pr), -std::cos(yr) * std::cos(pr)));

            float fIn = 0.0f, sIn = 0.0f, uIn = 0.0f;
            if (InputState::isDown(SDL_SCANCODE_W)) fIn += 1.0f;
            if (InputState::isDown(SDL_SCANCODE_S)) fIn -= 1.0f;
            if (InputState::isDown(SDL_SCANCODE_D)) sIn += 1.0f;
            if (InputState::isDown(SDL_SCANCODE_A)) sIn -= 1.0f;
            if (flyMode_) {
                if (InputState::isDown(SDL_SCANCODE_SPACE) || InputState::isDown(SDL_SCANCODE_E)) uIn += 1.0f;
                if (InputState::isDown(SDL_SCANCODE_LCTRL) || InputState::isDown(SDL_SCANCODE_Q)) uIn -= 1.0f;
            }
            float speed = flyMode_ ? rivercfg::TERRAIN_VIEW_FLY_SPEED : rivercfg::TERRAIN_VIEW_WALK_SPEED;
            if (InputState::isDown(SDL_SCANCODE_LSHIFT) || InputState::isDown(SDL_SCANCODE_RSHIFT)) speed *= rivercfg::TERRAIN_VIEW_SPEED_MULT;

            if (flyMode_) {
                // 飞行：W 沿视线飞（抬头升、低头冲），Space/Ctrl 垂直升降
                pos_ += (lookDir * fIn + right * sIn) * (speed * fdt);
                pos_.y += uIn * speed * fdt;
                pos_.y = std::max(pos_.y, tmap_.params.waterLevel + 2.5f); // 不穿到水下
            } else {
                // 贴地：沿地面坡度平滑贴合 terrainHeightAt（相对水位取高者，可涉水走过浅滩）
                pos_ += (fwdFlat * fIn + right * sIn) * (speed * fdt);
                pos_.y = terrainHeightAt(pos_.x, pos_.z) + 1.75f;
            }
            const float halfW = tmap_.params.worldSize * 0.5f - 20.0f;
            pos_.x = std::clamp(pos_.x, -halfW, halfW);
            pos_.z = std::clamp(pos_.z, -halfW, halfW);

            if (auto* tc = ecs::getComponentPtr<Transform3DComp>(scene_.get(), camera_)) {
                tc->transform.position = pos_;
                tc->transform.rotation = glm::vec3(pitchDeg_, yawDeg_, 0.0f);
            }

            hudTimer_ += dt;
            if (hudTimer_ >= 0.1) {
                hudTimer_ = 0.0;
                const float groundH = tmap_.heightAt(pos_.x, pos_.z);
                const float dx = pos_.x - tmap_.recommendedSite.centerX;
                const float dz = pos_.z - tmap_.recommendedSite.centerZ;
                char buf[384];
                std::snprintf(buf, sizeof(buf),
                              "时代 %s | 种子 %u | %s | 位置 (%.0f, %.1f, %.0f) | 地面高程 %.1fm | 海拔余量 %.1fm | 朝向 %.0f° | 距推荐城址 %.0fm",
                              currentStageName(), tmap_.params.seed, flyMode_ ? "飞行俯瞰" : "贴地漫游", pos_.x, pos_.y, pos_.z,
                              groundH, pos_.y - std::max(groundH, tmap_.params.waterLevel), yawDeg_, std::hypot(dx, dz));
                if (auto* lbl = ecs::getComponentPtr<TextLabelComp>(scene_.get(), infoLabel_)) lbl->text = buf;
            }
            scene_->update(dt);
        }

        void draw() { scene_->draw(); }

        float terrainHeightAt(float x, float z) const {
            return std::max(tmap_.heightAt(x, z), tmap_.params.waterLevel);
        }

        ~Terrain3DApp() {
            scene_.reset();     // 先销毁场景与 ECS 实体（释放渲染组件引用）
            renderSys_.reset(); // 释放 GPU 渲染系统与 GPU 贴图缓存（哪个文件创建就哪个文件释放）
            if (waterDepthSurface_ != nullptr) {
                SDL_DestroySurface(waterDepthSurface_); // CPU SDL_Surface 由本预览器创建并销毁
                waterDepthSurface_ = nullptr;
            }
            textSys_.reset();
        }

    private:
        const char* currentStageName() const {
            return currentStage_ == 0 ? "自然山河" : stagePlans_[static_cast<size_t>(currentStage_)].stageName.c_str();
        }

        void setStage(int stage) {
            if (stage < 0 || stage > 3 || stage == currentStage_) return;
            rebuildStage(stage); // 不动相机，直接对比同一地点的时代变化
        }

        void rebuildStage(int stage) {
            for (Entity e : stageEntities_) ecs::destroyEntity(scene_.get(), e);
            stageEntities_.clear();
            currentStage_ = stage;
            auto veg = baseVegetation_;
            if (stage > 0) riverworld::village::clearVillageVegetation(stagePlans_[static_cast<size_t>(stage)], veg);
            stageVegetationCount_ = veg.points.size();
            lastVegetationCounts_ = veg.counts;
            stageVegetationTris_ = 0;
            stageVillageTris_ = 0;

            const int cellsPerChunk = (tmap_.cols - 1) / 8;
            const float chunkWorld = static_cast<float>(cellsPerChunk) * tmap_.params.cellSize;
            for (int cz = 0; cz < 8; ++cz) {
                for (int cx = 0; cx < 8; ++cx) {
                    const float minX = tmap_.originX + static_cast<float>(cx) * chunkWorld;
                    const float minZ = tmap_.originZ + static_cast<float>(cz) * chunkWorld;
                    const float maxX = minX + chunkWorld, maxZ = minZ + chunkWorld;
                    MeshBuilder mb;
                    for (const auto& p : veg.points) {
                        if (p.x < minX || p.x >= maxX || p.z < minZ || p.z >= maxZ) continue;
                        addVegetationPoint(mb, p);
                    }
                    if (mb.indices.empty()) continue;
                    stageVegetationTris_ += mb.indices.size();
                    const Entity e = ecs::createEntity(scene_.get());
                    ecs::setComponent<ecs::Enabled>(scene_.get(), e, ecs::Enabled{true});
                    ecs::setComponent<Transform3DComp>(scene_.get(), e, Transform3DComp{});
                    ecs::setComponent<Drawable3DFlag>(scene_.get(), e, Drawable3DFlag{makeMarkerMaterial(), mb.toPackedMesh()});
                    stageEntities_.push_back(e);
                }
            }
            if (stage > 0) {
                Mesh villageMesh = riverworld::village::buildVillageMesh(stagePlans_[static_cast<size_t>(stage)], tmap_);
                stageVillageTris_ = villageMesh.indices.size();
                const Entity e = ecs::createEntity(scene_.get());
                ecs::setComponent<ecs::Enabled>(scene_.get(), e, ecs::Enabled{true});
                ecs::setComponent<Transform3DComp>(scene_.get(), e, Transform3DComp{});
                ecs::setComponent<Drawable3DFlag>(scene_.get(), e, Drawable3DFlag{makeMarkerMaterial(), std::move(villageMesh)});
                stageEntities_.push_back(e);
            }
            std::printf("[History] stage_%d %s | 房屋=%zu 植被=%zu 动态合批实体=%zu（相机保持不动）\n",
                        stage, currentStageName(), stage > 0 ? stagePlans_[static_cast<size_t>(stage)].houses.size() : size_t(0),
                        stageVegetationCount_, stageEntities_.size());
            std::fflush(stdout);
        }

        Entity addLabel(const std::string& text, float cxPx, float cyPx, int fontSize, SDL_Color col, int zOrder) {
            const Entity e = ecs::createEntity(scene_.get());
            ecs::setComponent<ecs::Enabled>(scene_.get(), e, ecs::Enabled{true});
            ecs::setComponent<Transform2DComp>(scene_.get(), e,
                Transform2DComp{Transform2D{glm::vec2(cxPx - 640.0f, 360.0f - cyPx), 0.0f, glm::vec2(1.0f, 1.0f)}, nullptr});
            ecs::setComponent<TextLabelComp>(scene_.get(), e, TextLabelComp{text, kFontPath, fontSize, col, zOrder});
            return e;
        }

        void setPresetView(int which) {
            const float cx = tmap_.recommendedSite.centerX, cz = tmap_.recommendedSite.centerZ;
            flyMode_ = true;
            if (which == 1) {
                // 主城盆地斜上方看河谷与河道 S 弯，画面不再放遮挡视线的选址地标
                setCamToward(glm::vec3(cx - 620.0f, 430.0f, cz + 1280.0f), glm::vec3(cx, 6.0f, cz - 120.0f));
            } else if (which == 2) {
                // 河口交汇处：干流与东北支流相交（约在 (190,170) 附近）
                const glm::vec2 conf(190.0f, 170.0f);
                setCamToward(glm::vec3(conf.x + 560.0f, 330.0f, conf.y + 780.0f), glm::vec3(conf.x - 60.0f, 2.0f, conf.y - 120.0f));
            } else {
                // 高空鸟瞰全 6km 山河画布
                setCamToward(glm::vec3(0.0f, 3450.0f, 3150.0f), glm::vec3(0.0f, 0.0f, -250.0f));
            }
            if (auto* tc = ecs::getComponentPtr<Transform3DComp>(scene_.get(), camera_)) {
                tc->transform.position = pos_;
                tc->transform.rotation = glm::vec3(pitchDeg_, yawDeg_, 0.0f);
            }
        }

        void setCamToward(const glm::vec3& from, const glm::vec3& to) {
            pos_ = from;
            const glm::vec3 d = to - from;
            yawDeg_ = wrapYaw(std::atan2(-d.x, -d.z) * 180.0f / kPi);
            const float horiz = std::hypot(d.x, d.z);
            pitchDeg_ = std::atan2(d.y, horiz) * 180.0f / kPi; // 目标低于相机时 d.y<0 -> pitch<0 朝下看
        }

        SDL_Window* window_ = nullptr;
        riverworld::terrain::TerrainMap tmap_;
        std::unique_ptr<ecs::Scene> scene_;
        std::unique_ptr<SdlGpuRenderSystem> renderSys_;
        std::unique_ptr<TextLabelSystem> textSys_;
        Entity camera_{}, cam2d_{}, infoLabel_{}, helpLabel_{}, waterEntity_{};
        SDL_Surface* waterDepthSurface_ = nullptr;
        std::array<float, 16> waterParams_{};
        double waterTimeSec_ = 0.0;
        bool waterVisible_ = true;
        std::array<riverworld::village::VillagePlan, 4> stagePlans_{};
        riverworld::terrain::VegetationField baseVegetation_{};
        std::vector<Entity> stageEntities_{};
        std::array<size_t, 4> lastVegetationCounts_{};
        size_t stageVegetationCount_ = 0, stageVegetationTris_ = 0, stageVillageTris_ = 0;
        int currentStage_ = 1;
        glm::vec3 pos_{0.0f};
        float yawDeg_ = 0.0f, pitchDeg_ = -20.0f;
        bool flyMode_ = true, dragging_ = false;
        double hudTimer_ = 0.0;
    };

} // namespace

namespace {
    Uint64 lastTick = 0;
    Uint64 fpsWindowStart = 0;
    int fpsFrames = 0;
}

SDL_AppResult SDLCALL SDL_AppInit(void** appstate, int argc, char* argv[]) {
    *appstate = nullptr;
    (void)argc; (void)argv;
#if _WIN32
    SetConsoleOutputCP(65001);
#endif

    ApplicationContext::getInstance().set<int>("vsync", 1);
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) || !TTF_Init()) {
        std::cerr << "SDL/TTF 初始化失败: " << SDL_GetError() << std::endl;
        return SDL_APP_FAILURE;
    }
    SDL_Window* window = SDL_CreateWindow("山河村落 3D · seed 20261227 (RiverWorld3D)", 1280, 720, SDL_WINDOW_RESIZABLE);
    if (!window) {
        std::cerr << "创建窗口失败: " << SDL_GetError() << std::endl;
        TTF_Quit(); SDL_Quit();
        return SDL_APP_FAILURE;
    }
    ApplicationContext::getInstance().set<SDL_Window*>("window", window);

    auto app = std::make_unique<Terrain3DApp>();
    if (!app->init(window)) return SDL_APP_FAILURE;
    ApplicationContext::getInstance().set<Application*>("app", nullptr);
    *appstate = app.release();
    lastTick = SDL_GetTicks();
    fpsWindowStart = lastTick;
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDLCALL SDL_AppEvent(void* appstate, SDL_Event* event) {
    if (!event) return SDL_APP_CONTINUE;
    if (event->type == SDL_EVENT_QUIT) return SDL_APP_SUCCESS;
    InputState::handleEvent(*event);
    auto* app = static_cast<Terrain3DApp*>(appstate);
    if (app && !app->handleEvent(*event)) return SDL_APP_SUCCESS;
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDLCALL SDL_AppIterate(void* appstate) {
    auto* app = static_cast<Terrain3DApp*>(appstate);
    if (!app) return SDL_APP_SUCCESS;
    const Uint64 now = SDL_GetTicks();
    double dt = static_cast<double>(now - lastTick) / 1000.0;
    lastTick = now;
    if (dt > 0.1) dt = 0.1;
    if (dt < 0.0) dt = 0.0;

    app->tick(dt);
    app->draw();
    InputState::endFrame();

    ++fpsFrames;
    if (now - fpsWindowStart >= 2000) {
        const double avgMs = static_cast<double>(now - fpsWindowStart) / std::max(1, fpsFrames);
        std::printf("[Terrain3D] FPS=%.1f (%.2f ms/帧)\n", 1000.0 / avgMs, avgMs);
        std::fflush(stdout);
        fpsWindowStart = now;
        fpsFrames = 0;
    }
    return SDL_APP_CONTINUE;
}

void SDLCALL SDL_AppQuit(void* appstate, SDL_AppResult result) {
    (void)result;
    delete static_cast<Terrain3DApp*>(appstate); // 先析构 app（释放 scene 与 GPU 系统），再 TTF_Quit/SDL_Quit
    TTF_Quit();
    SDL_Quit();
}
