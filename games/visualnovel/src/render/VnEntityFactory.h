#ifndef GAMEENGINEQ_VN_ENTITY_FACTORY_H
#define GAMEENGINEQ_VN_ENTITY_FACTORY_H

#include <string>
#include <unordered_map>
#include <vector>

#include "VnResourceStore.h"
#include "../core/VnTypes.h"
#include "ecs/Entity.h"
#include "ecs/Scene.h"

namespace vn {

    // 统一实体构造器：所有画面元素（背景、立绘、UI 色块、按钮文本、对话框、历史列表与预览、离屏缩略图）
    // 都通过它构造为普通的 ECS 实体（Transform2DComp + Drawable2DFlag + Enabled），不绕过 ECS 直绘。
    namespace entity {

        // 把 DrawInfoData 应用到一个实体上（按 transform 的 dst/src/center/r/flip 与材质 2d_tint 染色）
        void applyDrawInfo(ecs::Scene* scene, Entity e, const DrawInfoData& info,
                           VnResourceStore& resources, int zOrder, bool visible = true);

        // 直接基于给定 SDL_Surface* 应用四边形变换（origW/origH 默认取 surface 宽高；用于 UI 标签文本与 srcrect 裁剪）
        void applySurfaceQuad(ecs::Scene* scene, Entity e, SDL_Surface* surface,
                              float origW, float origH, const TransformData& t,
                              const Color4& color, int zOrder, bool visible = true);

        Entity createSurfaceQuad(ecs::Scene* scene, SDL_Surface* surface,
                                 float origW, float origH, const TransformData& t,
                                 const Color4& color, int zOrder, bool visible = true);

        Entity createFromDrawInfo(ecs::Scene* scene, const DrawInfoData& info,
                                  VnResourceStore& resources, int zOrder, bool visible = true);

        // 纯色矩形实体（借用引擎内置白图约定 surface=nullptr + 2d_tint 染色，不创建/不释放任何白图）
        Entity createColorRect(ecs::Scene* scene,
                               float x, float y, float w, float h, const Color4& color, int zOrder,
                               bool visible = true);

        // 文字标签实体：调用方提供 uiLabelSurface 生成的白色文字 surface 及像素尺寸（cache 生命周期由 VnResourceStore 管理）
        // 若希望文字随场景持久存在、不依赖 UI 标签缓存，请用 textDrawInfo() 构造 DrawInfoData 并注册到 runtime.resourceDeclarations。
        DrawInfoData makeTextDrawInfo(const std::string& id, int layer, int order,
                                      const std::string& textureId,
                                      float x, float y, float w, float h,
                                      const Color4& color = {});

        // 由文字 surface 直接生成一个实体（用于主场景按 DrawInfo 管理的文字纹理 id 或 UI 临时文本）
        Entity createTextFromSurface(ecs::Scene* scene, SDL_Surface* surface,
                                     float x, float y, float w, float h,
                                     const Color4& color, int zOrder, bool visible = true);

        // 排序规则与原作 render_util.lua 完全一致：(layer, order, id) 升序，返回排序后的指针序列
        std::vector<const DrawInfoData*> sortDrawInfos(const std::vector<DrawInfoData>& infos);

        // 把一组 DrawInfo 批量同步为场景中的一组实体（新建差集、更新交集、销毁多余实体，全部立即执行）。
        // outEntities 的键为 DrawInfo.id（仅针对该 map 管理的实体，不影响场景中的相机或 UI 实体）。
        void syncDrawInfoEntities(ecs::Scene* scene,
                                  std::vector<DrawInfoData> infos,
                                  std::unordered_map<std::string, Entity>& outEntities,
                                  VnResourceStore& resources,
                                  bool visible = true,
                                  int zOrderBase = 0);

    } // namespace entity

} // namespace vn

#endif // GAMEENGINEQ_VN_ENTITY_FACTORY_H
