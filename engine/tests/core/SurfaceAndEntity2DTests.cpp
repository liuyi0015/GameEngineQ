#include "TestFramework.h"

#include <filesystem>

#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>

#include "core/SurfaceLoader.h"
#include "ecs/BaseComponents.h"
#include "ecs/Util.h"
#include "ecs/comps/RenderComponents.h"
#include "ecs/util/Entity2DUtil.h"
#include "ecs/util/TransformSceneUtil.h"

TEST_CASE("core/surface-loader loads RGBA32 and downscales with caller-owned manual release") {
    // 测试内自建 64x32 临时 PNG，验证加载缩小；每个 surface 都在创建它的作用域里显式销毁
    const std::string path = "ge_surface_loader_tmp.png";
    SDL_Surface* src = SDL_CreateSurface(64, 32, SDL_PIXELFORMAT_RGBA32);
    CHECK_TRUE(src != nullptr);
    CHECK_TRUE(SDL_FillSurfaceRect(src, nullptr, SDL_MapSurfaceRGBA(src, 200, 100, 50, 255)));
    CHECK_TRUE(IMG_SavePNG(src, path.c_str()));
    SDL_DestroySurface(src);
    src = nullptr;

    float ow = 0.0f, oh = 0.0f;
    SDL_Surface* loaded = surfaceutil::loadImageSurfaceRGBA(path, 32, &ow, &oh);
    CHECK_TRUE(loaded != nullptr);
    if (loaded != nullptr) {
        CHECK_EQ(loaded->w, 32);
        CHECK_EQ(loaded->h, 16);
        CHECK_EQ(loaded->format, SDL_PIXELFORMAT_RGBA32);
        CHECK_NEAR(ow, 64.0f, 0.01f);
        CHECK_NEAR(oh, 32.0f, 0.01f);
        SDL_DestroySurface(loaded); // 调用方创建（拿到）所有权，调用方手动释放
        loaded = nullptr;
    }

    CHECK_TRUE(surfaceutil::loadImageSurfaceRGBA("no_such_image_file_98765.png") == nullptr);
    std::filesystem::remove(path);
}

TEST_CASE("core/entity2d-util builds pure ECS quads and color rects with shared UV convention") {
    ecs::Scene scene;

    // 纯色块：借用引擎内置白图（surface == nullptr），不创建任何外部 surface
    Entity rect = ecs2d::createColorRect2D(&scene, -50.0f, -20.0f, 100.0f, 40.0f,
                                           glm::vec4(0.2f, 0.4f, 0.8f, 0.5f), 3, true);
    const auto* d = ecs::getComponentPtr<Drawable2DFlag>(&scene, rect);
    const auto* t = ecs::getComponentPtr<Transform2DComp>(&scene, rect);
    CHECK_TRUE(d != nullptr && t != nullptr);
    CHECK_EQ(d->z_order, 3);
    CHECK_NEAR(t->transform.position.x, -50.0f, 0.001f);
    CHECK_NEAR(t->transform.position.y, -20.0f, 0.001f);
    CHECK_EQ(std::any_cast<std::string>(d->material.passRecipeMap.at("shader_pipeline")), std::string("2d_tint"));
    // uv_rect 与顶点 UV 同时写入，分别服务 GPU（内置单位四边形 UV）与软渲染（顶点 UV）
    const auto& uv0 = std::any_cast<const glm::vec4&>(d->material.passRecipeMap.at("uv_rect"));
    CHECK_NEAR(uv0.x, 0.0f, 0.0001f);
    CHECK_NEAR(uv0.z, 1.0f, 0.0001f);

    // 裁剪 UV 直接写进 4 个顶点，保证 GPU 与软渲染采样完全一致
    ecs2d::applyQuad2D(&scene, rect, nullptr, glm::vec4(0.0f, -40.0f, 80.0f, 40.0f),
                       glm::vec4(0.25f, 0.5f, 0.5f, 0.25f), glm::vec2(10.0f, 20.0f), 15.0f,
                       glm::vec4(1, 1, 1, 1), 2, true);
    const auto* d2 = ecs::getComponentPtr<Drawable2DFlag>(&scene, rect);
    CHECK_EQ(d2->mesh.vertices.size(), static_cast<size_t>(4));
    const auto& v0 = std::any_cast<const VertexAttrib2D&>(d2->mesh.vertices[0]);
    const auto& v2 = std::any_cast<const VertexAttrib2D&>(d2->mesh.vertices[2]);
    CHECK_NEAR(v0.uv.x, 0.25f, 0.0001f);
    CHECK_NEAR(v0.uv.y, 0.5f, 0.0001f);
    CHECK_NEAR(v2.uv.x, 0.75f, 0.0001f);
    CHECK_NEAR(v2.uv.y, 0.75f, 0.0001f);
    const auto* t2 = ecs::getComponentPtr<Transform2DComp>(&scene, rect);
    CHECK_NEAR(t2->transform.rotation, 15.0f, 0.0001f);
}
