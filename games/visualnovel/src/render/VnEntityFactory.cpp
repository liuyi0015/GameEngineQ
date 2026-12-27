#include "VnEntityFactory.h"

#include <algorithm>

#include <SDL3/SDL.h>

#include "ecs/BaseComponents.h"
#include "ecs/Util.h"
#include "ecs/comps/RenderComponents.h"
#include "ecs/util/Entity2DUtil.h"

namespace vn::entity {

    void applySurfaceQuad(ecs::Scene* scene, Entity e, SDL_Surface* surface,
                          float origW, float origH, const TransformData& t,
                          const Color4& color, int zOrder, bool visible) {
        if (surface == nullptr) {
            ecs::setComponent<ecs::Enabled>(scene, e, ecs::Enabled{false});
            return;
        }
        if (origW <= 0.0f) origW = static_cast<float>(surface->w);
        if (origH <= 0.0f) origH = static_cast<float>(surface->h);

        const float dstW = t.dst.w;
        const float dstH = t.dst.h;
        const float ox = t.center.x;
        const float oy = t.center.y;

        float u0 = 0.0f, v0 = 0.0f, du = 1.0f, dv = 1.0f;
        if (t.srcExplicit) {
            const RectF& s = t.src;
            if (s.x <= 0.0f && s.y <= 0.0f && s.w >= origW - 0.5f && s.h >= origH - 0.5f) {
                u0 = 0.0f; v0 = 0.0f; du = 1.0f; dv = 1.0f;
            } else {
                u0 = std::clamp(s.x / origW, 0.0f, 1.0f);
                v0 = std::clamp(s.y / origH, 0.0f, 1.0f);
                du = std::clamp(s.w / origW, 0.0f, std::max(0.0f, 1.0f - u0));
                dv = std::clamp(s.h / origH, 0.0f, std::max(0.0f, 1.0f - v0));
            }
        }
        if (t.flip) {
            u0 = u0 + du;
            du = -du;
        }

        // 复用引擎 Entity2DUtil：裁剪 UV 写进顶点 UV（GPU 与软渲染一致），纯色不经此处
        const glm::vec4 localRect(-ox, oy - dstH, dstW, dstH);
        const glm::vec4 uv(u0, v0, du, dv);
        const glm::vec2 pivotWorld((t.dst.x + ox) - LOGICAL_W * 0.5f,
                                   LOGICAL_H * 0.5f - (t.dst.y + oy));
        ecs2d::applyQuad2D(scene, e, surface, localRect, uv, pivotWorld, -t.r,
                           glm::vec4(color.r, color.g, color.b, color.a), zOrder, visible);
    }

    Entity createSurfaceQuad(ecs::Scene* scene, SDL_Surface* surface,
                             float origW, float origH, const TransformData& t,
                             const Color4& color, int zOrder, bool visible) {
        Entity e = ecs::createEntity(scene);
        applySurfaceQuad(scene, e, surface, origW, origH, t, color, zOrder, visible);
        return e;
    }

    void applyDrawInfo(ecs::Scene* scene, Entity e, const DrawInfoData& info,
                       VnResourceStore& resources, int zOrder, bool visible) {
        SDL_Surface* surface = resources.getSurface(info.textureId);
        if (surface == nullptr) {
            ecs::setComponent<ecs::Enabled>(scene, e, ecs::Enabled{false});
            static std::unordered_set<std::string> warnedIds;
            if (warnedIds.insert(info.textureId).second) {
                SDL_Log("[VN] DrawInfo '%s' 引用的贴图 textureId '%s' 未加载，隐藏该实体",
                        info.id.c_str(), info.textureId.c_str());
            }
            return;
        }
        float origW = 0.0f, origH = 0.0f;
        resources.getOrigSize(info.textureId, origW, origH);
        applySurfaceQuad(scene, e, surface, origW, origH, info.transform,
                         info.color, zOrder, visible && info.enabled);
    }

    Entity createFromDrawInfo(ecs::Scene* scene, const DrawInfoData& info,
                              VnResourceStore& resources, int zOrder, bool visible) {
        Entity e = ecs::createEntity(scene);
        ecs::setComponent<ecs::Name>(scene, e, ecs::Name{info.id});
        applyDrawInfo(scene, e, info, resources, zOrder, visible);
        return e;
    }

    Entity createColorRect(ecs::Scene* scene,
                           float x, float y, float w, float h, const Color4& color, int zOrder,
                           bool visible) {
        // 与 createSurfaceQuad 保持同一 pivot 约定：position 为逻辑左上角映射的世界坐标，局部顶点 y 为 [-h, 0]
        const glm::vec4 localRect(0.0f, -h, w, h);
        const glm::vec2 pivotWorld(x - LOGICAL_W * 0.5f, LOGICAL_H * 0.5f - y);
        Entity e = ecs::createEntity(scene);
        ecs2d::applyQuad2D(scene, e, nullptr, localRect, glm::vec4(0.0f, 0.0f, 1.0f, 1.0f),
                           pivotWorld, 0.0f, glm::vec4(color.r, color.g, color.b, color.a), zOrder, visible);
        return e;
    }

    DrawInfoData makeTextDrawInfo(const std::string& id, int layerId, int order,
                                  const std::string& textureId,
                                  float x, float y, float w, float h,
                                  const Color4& color) {
        DrawInfoData d;
        d.id = id;
        d.layer = layerId;
        d.order = order;
        d.textureId = textureId;
        d.transform.dst = {x, y, w, h};
        d.transform.src = {0.0f, 0.0f, w, h};
        d.transform.srcExplicit = true;
        d.color = color;
        return d;
    }

    Entity createTextFromSurface(ecs::Scene* scene, SDL_Surface* surface,
                                 float x, float y, float w, float h,
                                 const Color4& color, int zOrder, bool visible) {
        TransformData t{};
        t.dst = {x, y, w, h};
        t.srcExplicit = false;
        return createSurfaceQuad(scene, surface,
                                 surface != nullptr ? static_cast<float>(surface->w) : 1.0f,
                                 surface != nullptr ? static_cast<float>(surface->h) : 1.0f,
                                 t, color, zOrder, visible);
    }

    std::vector<const DrawInfoData*> sortDrawInfos(const std::vector<DrawInfoData>& infos) {
        std::vector<const DrawInfoData*> out;
        out.reserve(infos.size());
        for (const auto& d : infos) out.push_back(&d);
        std::sort(out.begin(), out.end(), [](const DrawInfoData* a, const DrawInfoData* b) {
            if (a->layer != b->layer) return a->layer < b->layer;
            if (a->order != b->order) return a->order < b->order;
            return a->id < b->id;
        });
        return out;
    }

    void syncDrawInfoEntities(ecs::Scene* scene,
                              std::vector<DrawInfoData> infos,
                              std::unordered_map<std::string, Entity>& outEntities,
                              VnResourceStore& resources,
                              bool visible,
                              int zOrderBase) {
        std::unordered_set<std::string> aliveIds;
        aliveIds.reserve(infos.size());
        for (const auto& d : infos) aliveIds.insert(d.id);

        for (auto it = outEntities.begin(); it != outEntities.end();) {
            if (!aliveIds.contains(it->first)) {
                if (ecs::isEntityAlive(scene, it->second)) ecs::destroyEntity(scene, it->second);
                it = outEntities.erase(it);
            } else {
                ++it;
            }
        }

        auto sorted = sortDrawInfos(infos);
        int z = zOrderBase;
        for (const DrawInfoData* d : sorted) {
            Entity e = 0;
            const auto it = outEntities.find(d->id);
            if (it == outEntities.end() || !ecs::isEntityAlive(scene, it->second)) {
                e = createFromDrawInfo(scene, *d, resources, z, visible);
                outEntities[d->id] = e;
            } else {
                e = it->second;
                applyDrawInfo(scene, e, *d, resources, z, visible);
            }
            ++z;
        }
    }

} // namespace vn::entity
