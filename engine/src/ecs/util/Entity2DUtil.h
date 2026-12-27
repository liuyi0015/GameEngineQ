#ifndef GAMEENGINEQ_ENTITY2D_UTIL_H
#define GAMEENGINEQ_ENTITY2D_UTIL_H

#include <glm/vec2.hpp>
#include <glm/vec4.hpp>

#include <SDL3/SDL_surface.h>

#include "ecs/Scene.h"

// 通用 2D 四边形/纯色块 ECS 实体构造原语。
// 所有函数只操作普通 ECS 组件（Transform2DComp / Enabled / Drawable2DFlag），不做任何立即模式直绘。
// 统一使用 "2d_tint" 管线 + "frag_params" RGBA 乘色 + 顶点 UV，保证 GPU Render2DPass 与 CPU SoftRender 结果一致。
// 本文件不创建也不释放 SDL_Surface（表面指针由调用方借用并负责释放），无隐藏内存所有权。
namespace ecs2d {

    // 把实体 e 配置为一个四边形精灵：
    // - surface：贴图指针（调用方借用，本工具不释放）。传 nullptr 表示纯色块（GPU 用引擎内置白图、软渲染用白色顶点色）。
    // - localRect：相对旋转 pivot 的局部矩形 {leftX, bottomY, width, height}（Y 向上为正；bottomY 通常为负值）。
    // - uvRect：{u0, v0, du, dv}，同时写入材质 "uv_rect"（供 GPU Pass 用内置单位四边形采样）和 mesh 顶点 UV（供软渲染采样），
    //   保证两个后端最终采样 UV 完全一致。
    // - pivotWorld：实体 Transform2DComp.position（世界坐标，即旋转中心）。
    // - rotationDeg：Transform2DComp.rotation（度，Y-up 坐标逆时针为正）。
    void applyQuad2D(ecs::Scene* scene, Entity e, SDL_Surface* surface,
                     const glm::vec4& localRect, const glm::vec4& uvRect,
                     const glm::vec2& pivotWorld, float rotationDeg,
                     const glm::vec4& color, int zOrder = 0, bool visible = true);

    Entity createQuad2D(ecs::Scene* scene, SDL_Surface* surface,
                        const glm::vec4& localRect, const glm::vec4& uvRect,
                        const glm::vec2& pivotWorld, float rotationDeg,
                        const glm::vec4& color, int zOrder = 0, bool visible = true);

    // 纯色矩形实体：leftX / bottomY 为左下角世界坐标（Y 向上），w / h 为像素尺寸。
    // surface 传 nullptr，借用引擎内置白图/白色顶点色，调用方无需创建或销毁任何白图。
    void applyColorRect2D(ecs::Scene* scene, Entity e,
                          float leftX, float bottomY, float w, float h,
                          const glm::vec4& color, int zOrder = 0, bool visible = true);

    Entity createColorRect2D(ecs::Scene* scene,
                             float leftX, float bottomY, float w, float h,
                             const glm::vec4& color, int zOrder = 0, bool visible = true);

} // namespace ecs2d

#endif // GAMEENGINEQ_ENTITY2D_UTIL_H
