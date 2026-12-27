#include "Entity2DUtil.h"

#include <array>
#include <utility>

#include "ecs/BaseComponents.h"
#include "ecs/Util.h"
#include "ecs/comps/RenderComponents.h"
#include "ecs/util/TransformSceneUtil.h"

namespace ecs2d {

    namespace {
        void writeQuadComponents(ecs::Scene* scene, Entity e, SDL_Surface* surface,
                                 const glm::vec4& localRect, const glm::vec4& uvRect,
                                 const glm::vec2& pivotWorld, float rotationDeg,
                                 const glm::vec4& color, int zOrder, bool visible) {
            const float leftX = localRect.x;
            const float bottomY = localRect.y;
            const float rightX = leftX + localRect.z;
            const float topY = bottomY + localRect.w;
            const float u0 = uvRect.x, v0 = uvRect.y;
            const float du = uvRect.z, dv = uvRect.w;

            Mesh mesh;
            mesh.vertices.reserve(4);
            mesh.vertices.push_back(VertexAttrib2D{{leftX, topY}, {u0, v0}, {1.0f, 1.0f, 1.0f, 1.0f}});
            mesh.vertices.push_back(VertexAttrib2D{{rightX, topY}, {u0 + du, v0}, {1.0f, 1.0f, 1.0f, 1.0f}});
            mesh.vertices.push_back(VertexAttrib2D{{rightX, bottomY}, {u0 + du, v0 + dv}, {1.0f, 1.0f, 1.0f, 1.0f}});
            mesh.vertices.push_back(VertexAttrib2D{{leftX, bottomY}, {u0, v0 + dv}, {1.0f, 1.0f, 1.0f, 1.0f}});
            mesh.indices.emplace_back(0, 1, 2);
            mesh.indices.emplace_back(0, 2, 3);

            ecs::setComponent<Transform2DComp>(scene, e, Transform2DComp{
                Transform2D{pivotWorld, rotationDeg, glm::vec2(1.0f, 1.0f)}, nullptr});
            ecs::setComponent<ecs::Enabled>(scene, e, ecs::Enabled{visible});

            Material material;
            material.passRecipeMap["shader_pipeline"] = std::string("2d_tint");
            material.passRecipeMap["2dprocess"] = SoftRecipe{"2d_tint", {255, 255, 255, 255}, surface};
            std::array<float, 16> params{};
            params[0] = color.r; params[1] = color.g; params[2] = color.b; params[3] = color.a;
            material.passRecipeMap["frag_params"] = params;
            // GPU Render2DPass 用内置单位四边形 UV + uv_rect 计算采样 UV；软渲染用 mesh 顶点 UV。
            // 同一裁剪 UV 同时写入两者，两端各自读取自己的通道，最终采样 UV 完全一致且不重复裁剪。
            material.passRecipeMap["uv_rect"] = uvRect;

            ecs::setComponent<Drawable2DFlag>(scene, e, Drawable2DFlag{zOrder, std::move(material), std::move(mesh)});
        }
    }

    void applyQuad2D(ecs::Scene* scene, Entity e, SDL_Surface* surface,
                     const glm::vec4& localRect, const glm::vec4& uvRect,
                     const glm::vec2& pivotWorld, float rotationDeg,
                     const glm::vec4& color, int zOrder, bool visible) {
        if (scene == nullptr) return;
        writeQuadComponents(scene, e, surface, localRect, uvRect, pivotWorld, rotationDeg, color, zOrder, visible);
    }

    Entity createQuad2D(ecs::Scene* scene, SDL_Surface* surface,
                        const glm::vec4& localRect, const glm::vec4& uvRect,
                        const glm::vec2& pivotWorld, float rotationDeg,
                        const glm::vec4& color, int zOrder, bool visible) {
        Entity e = ecs::createEntity(scene);
        applyQuad2D(scene, e, surface, localRect, uvRect, pivotWorld, rotationDeg, color, zOrder, visible);
        return e;
    }

    void applyColorRect2D(ecs::Scene* scene, Entity e,
                          float leftX, float bottomY, float w, float h,
                          const glm::vec4& color, int zOrder, bool visible) {
        applyQuad2D(scene, e, nullptr, glm::vec4(0.0f, 0.0f, w, h), glm::vec4(0.0f, 0.0f, 1.0f, 1.0f),
                    glm::vec2(leftX, bottomY), 0.0f, color, zOrder, visible);
    }

    Entity createColorRect2D(ecs::Scene* scene,
                             float leftX, float bottomY, float w, float h,
                             const glm::vec4& color, int zOrder, bool visible) {
        Entity e = ecs::createEntity(scene);
        applyColorRect2D(scene, e, leftX, bottomY, w, h, color, zOrder, visible);
        return e;
    }

} // namespace ecs2d
