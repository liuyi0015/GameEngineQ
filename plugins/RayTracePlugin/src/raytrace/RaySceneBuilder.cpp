#include "RaySceneBuilder.h"

#include <any>
#include <stdexcept>
#include <unordered_map>
#include <vector>

#include "glm/geometric.hpp"
#include "glm/mat4x4.hpp"
#include "glm/trigonometric.hpp"

#include "ecs/Util.h"
#include "ecs/BaseComponents.h"
#include "ecs/comps/LightComponents.h"
#include "ecs/comps/RenderComponents.h"
#include "ecs/util/TransformSceneUtil.h"
#include "ecs/Scene.h"
#include "ecs/systems/render-chain/MaterialShaderUtil.h"
#include "ecs/systems/render-chain/Upload3DPass.h"

namespace {
    struct LocalVertex3D {
        glm::vec3 pos, normal;
        glm::vec2 uv;
        glm::vec3 color;
    };

    LocalVertex3D convertVertex(const std::any& value) {
        if (const auto* v = std::any_cast<Vertex3D>(&value)) {
            return {v->pos, v->normal, v->uv, {v->color.r, v->color.g, v->color.b}};
        }
        if (const auto* c = std::any_cast<ColorVertex3D>(&value)) {
            return {c->pos, glm::vec3(0.0f), glm::vec2(0.0f), {c->color.r, c->color.g, c->color.b}};
        }
        throw std::runtime_error("RayTracePlugin: Drawable3DFlag 包含不支持的顶点类型（仅支持 Vertex3D 或 ColorVertex3D）");
    }

    bool enabledEntity(ecs::Scene* scene, Entity entity) {
        const auto* enabled = ecs::getComponentPtr<ecs::Enabled>(scene, entity);
        return enabled == nullptr || enabled->value;
    }
}

bool buildRaySceneSnapshot(ecs::Scene* scene, Entity cameraEntity,
                           const RayRenderSettings& settings, RaySceneSnapshot& out,
                           std::string* errorMessage) {
    out = RaySceneSnapshot{};
    out.settings = settings;

    if (scene == nullptr) {
        if (errorMessage) *errorMessage = "RayTracePlugin: scene 为空";
        return false;
    }
    const auto* camTransform = ecs::getComponentPtr<Transform3DComp>(scene, cameraEntity);
    if (camTransform == nullptr) {
        if (errorMessage) *errorMessage = "RayTracePlugin: 相机实体缺少 Transform3DComp";
        return false;
    }

    // 相机位姿直接由世界矩阵推导，与 Render3DPass 的 view = inverse(M) 完全一致
    const glm::mat4 camWorld = TransformSceneUtil::computeLocalToWorldMatrix(*camTransform, scene);
    out.settings.cameraPos = glm::vec3(camWorld[3]);
    const glm::vec4 fwd4 = camWorld * glm::vec4(0.0f, 0.0f, -1.0f, 0.0f);
    const glm::vec4 up4 = camWorld * glm::vec4(0.0f, 1.0f, 0.0f, 0.0f);
    if (glm::length(glm::vec3(fwd4)) > 1e-6f) out.settings.cameraForward = glm::normalize(glm::vec3(fwd4));
    if (glm::length(glm::vec3(up4)) > 1e-6f) out.settings.cameraUp = glm::normalize(glm::vec3(up4));

    // 收集光源（按实体 id 升序稳定顺序）
    std::vector<Entity> lightEntities;
    for (Entity e : ecs::getEntities<DirectionalLightComp>(scene)) lightEntities.push_back(e);
    for (Entity e : ecs::getEntities<PointLightComp>(scene)) lightEntities.push_back(e);
    for (Entity e : ecs::getEntities<SpotLightComp>(scene)) lightEntities.push_back(e);
    std::sort(lightEntities.begin(), lightEntities.end());
    for (Entity entity : lightEntities) {
        if (!enabledEntity(scene, entity)) continue;
        if (const auto* d = ecs::getComponentPtr<DirectionalLightComp>(scene, entity)) {
            RayLight rl{};
            rl.type = 0;
            rl.direction = glm::length(d->direction) > 1e-6f ? glm::normalize(d->direction) : glm::vec3(0, -1, 0);
            rl.color = d->color;
            rl.intensity = d->intensity;
            out.lights.push_back(rl);
        }
        if (const auto* p = ecs::getComponentPtr<PointLightComp>(scene, entity)) {
            const auto* t = ecs::getComponentPtr<Transform3DComp>(scene, entity);
            if (t == nullptr) continue; // 无位置点光跳过（与 GPU collect 报错策略不同：此处尽量出图）
            const glm::mat4 w = TransformSceneUtil::computeLocalToWorldMatrix(*t, scene);
            RayLight rl{};
            rl.type = 1;
            rl.position = glm::vec3(w[3]);
            rl.color = p->color;
            rl.intensity = p->intensity;
            rl.range = p->range;
            out.lights.push_back(rl);
        }
        if (const auto* s = ecs::getComponentPtr<SpotLightComp>(scene, entity)) {
            const auto* t = ecs::getComponentPtr<Transform3DComp>(scene, entity);
            if (t == nullptr) continue;
            const glm::mat4 w = TransformSceneUtil::computeLocalToWorldMatrix(*t, scene);
            RayLight rl{};
            rl.type = 2;
            rl.position = glm::vec3(w[3]);
            rl.direction = glm::length(s->direction) > 1e-6f ? glm::normalize(s->direction) : glm::vec3(0, -1, 0);
            rl.color = s->color;
            rl.intensity = s->intensity;
            rl.range = s->range;
            rl.cosInner = std::cos(glm::radians(s->innerConeDegrees));
            rl.cosOuter = std::cos(glm::radians(s->outerConeDegrees));
            out.lights.push_back(rl);
        }
    }

    // 收集几何与材质（按实体 id 升序，保证三角形顺序确定）
    std::unordered_map<SDL_Surface*, int> surfaceToTexIndex;
    std::vector<Entity> drawables = ecs::getEntities<Drawable3DFlag>(scene);
    std::sort(drawables.begin(), drawables.end());

    for (Entity entity : drawables) {
        if (!enabledEntity(scene, entity)) continue;
        const auto* drawable = ecs::getComponentPtr<Drawable3DFlag>(scene, entity);
        if (drawable == nullptr || drawable->mesh.vertices.empty() || drawable->mesh.indices.empty()) continue;
        const auto* transformComp = ecs::getComponentPtr<Transform3DComp>(scene, entity);
        const glm::mat4 model = transformComp != nullptr
            ? TransformSceneUtil::computeLocalToWorldMatrix(*transformComp, scene)
            : glm::mat4(1.0f);
        const glm::mat3 normalMat = glm::transpose(glm::inverse(glm::mat3(model)));

        // 解包该实体全部顶点（类型不符 convertVertex 直接抛异常）
        std::vector<LocalVertex3D> localVerts;
        localVerts.reserve(drawable->mesh.vertices.size());
        for (const auto& anyV : drawable->mesh.vertices) localVerts.push_back(convertVertex(anyV));

        // 材质：贴图复用 resolveMaterialSurface（3dprocess SoftRecipe 或 texture_surface）
        RayMaterialData matData{};
        if (const auto it = drawable->material.passRecipeMap.find("ray_material");
            it != drawable->material.passRecipeMap.end()) {
            matData.params = std::any_cast<RayMaterial>(it->second); // 类型不符直接抛 bad_any_cast
        }
        SDL_Surface* surface = resolveMaterialSurface(drawable->material);
        if (surface != nullptr) {
            auto it = surfaceToTexIndex.find(surface);
            if (it != surfaceToTexIndex.end()) {
                matData.textureIndex = it->second;
            } else {
                SDL_Surface* rgba = SDL_ConvertSurface(surface, SDL_PIXELFORMAT_RGBA32);
                if (rgba != nullptr) {
                    RayTexture rt{};
                    rt.width = rgba->w;
                    rt.height = rgba->h;
                    rt.rgba.resize(static_cast<size_t>(rgba->w) * rgba->h * 4);
                    // 用 SDL_GetRGBA 避免手动猜测通道掩码顺序
                    const SDL_PixelFormatDetails* fmtDetails = SDL_GetPixelFormatDetails(rgba->format);
                    for (int y = 0; y < rgba->h; ++y) {
                        for (int x = 0; x < rgba->w; ++x) {
                            const uint32_t* row = reinterpret_cast<const uint32_t*>(
                                static_cast<const uint8_t*>(rgba->pixels) + y * rgba->pitch);
                            uint8_t r = 0, g = 0, b = 0, a = 0;
                            SDL_GetRGBA(row[x], fmtDetails, nullptr, &r, &g, &b, &a);
                            const size_t off = static_cast<size_t>(y * rgba->w + x) * 4;
                            rt.rgba[off] = r; rt.rgba[off + 1] = g; rt.rgba[off + 2] = b; rt.rgba[off + 3] = 255;
                        }
                    }
                    SDL_DestroySurface(rgba);
                    const int texIdx = static_cast<int>(out.textures.size());
                    out.textures.push_back(std::move(rt));
                    surfaceToTexIndex[surface] = texIdx;
                    matData.textureIndex = texIdx;
                }
            }
        }
        const int matIndex = static_cast<int>(out.materials.size());
        out.materials.push_back(matData);

        for (const auto& idx3 : drawable->mesh.indices) {
            const int i0 = idx3.x, i1 = idx3.y, i2 = idx3.z;
            if (i0 < 0 || i1 < 0 || i2 < 0 ||
                i0 >= static_cast<int>(localVerts.size()) ||
                i1 >= static_cast<int>(localVerts.size()) ||
                i2 >= static_cast<int>(localVerts.size())) {
                continue; // 非法索引保护性跳过，不越界崩溃
            }
            const LocalVertex3D& lv0 = localVerts[i0];
            const LocalVertex3D& lv1 = localVerts[i1];
            const LocalVertex3D& lv2 = localVerts[i2];
            RayTriangle rt{};
            rt.v0 = glm::vec3(model * glm::vec4(lv0.pos, 1.0f));
            rt.v1 = glm::vec3(model * glm::vec4(lv1.pos, 1.0f));
            rt.v2 = glm::vec3(model * glm::vec4(lv2.pos, 1.0f));
            rt.n0 = glm::normalize(normalMat * lv0.normal);
            rt.n1 = glm::normalize(normalMat * lv1.normal);
            rt.n2 = glm::normalize(normalMat * lv2.normal);
            // 若三个顶点法线任一为零向量（如无平滑法线的 ColorVertex3D），统一用面法线
            if (glm::length(lv0.normal) < 1e-5f || glm::length(lv1.normal) < 1e-5f || glm::length(lv2.normal) < 1e-5f) {
                const glm::vec3 fn = glm::cross(rt.v1 - rt.v0, rt.v2 - rt.v0);
                const glm::vec3 n = glm::length(fn) > 1e-9f ? glm::normalize(fn) : glm::vec3(0, 1, 0);
                rt.n0 = rt.n1 = rt.n2 = n;
            }
            rt.uv0 = lv0.uv; rt.uv1 = lv1.uv; rt.uv2 = lv2.uv;
            rt.c0 = lv0.color; rt.c1 = lv1.color; rt.c2 = lv2.color;
            rt.materialIndex = matIndex;
            out.triangles.push_back(rt);
        }
    }

    return true;
}
