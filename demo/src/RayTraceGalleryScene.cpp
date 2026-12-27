#include "RayTraceGalleryContent.h"
#include "RayTraceGalleryScene.h"

#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>

#include "SDL3/SDL.h"
#include "SDL3/SDL_scancode.h"
#include "SDL3_image/SDL_image.h"
#include "glm/common.hpp"
#include "glm/geometric.hpp"
#include "glm/trigonometric.hpp"

#include "ModelLoader.h"
#include "core/Context.hpp"
#include "core/ResourceManager.hpp"
#include "ecs/BaseComponents.h"
#include "ecs/Util.h"
#include "ecs/comps/LightComponents.h"
#include "ecs/comps/RenderComponents.h"
#include "ecs/systems/render-chain/Upload3DPass.h"
#include "ecs/systems/render-chain/SdlGpuRenderSystem.h"
#include "ecs/util/TransformSceneUtil.h"
#include "input/InputState.h"
#include "raytrace/RaySceneBuilder.h"
#include "raytrace/RayTracer.h"
#include "transform/transform3d/Transform3DUtil.h"
#include "3d-systems/CameraControlSystem.h"

RayTraceDisplaySystem::RayTraceDisplaySystem(Entity cameraEntity, int previewWidth, int previewHeight)
    : cameraEntity(cameraEntity), previewWidth(previewWidth), previewHeight(previewHeight) {
    surface = SDL_CreateSurface(previewWidth, previewHeight, SDL_PIXELFORMAT_RGBA32);
    if (surface == nullptr) {
        throw std::runtime_error(std::string("光追预览 surface 创建失败: ") + SDL_GetError());
    }
}

RayTraceDisplaySystem::~RayTraceDisplaySystem() {
    if (surface != nullptr) {
        SDL_DestroySurface(surface);
        surface = nullptr;
    }
}

void RayTraceDisplaySystem::update(double deltaTime) {
    (void)deltaTime;
    if (InputState::isPressed(SDL_SCANCODE_P)) {
        const std::string fileName = "raytrace_gallery_1280x960.png";
        std::cout << "正在渲染高清光追图片 (" << fileName << ")，约需十几秒，请稍候..." << std::endl;
        renderHighResToFile(fileName);
    }
}

void RayTraceDisplaySystem::renderHighResToFile(const std::string& path) {
    RayRenderSettings settings;
    settings.width = 1280;
    settings.height = 960;
    settings.shadowSamples = 24;
    settings.aoSamples = 24;
    settings.aoDistance = 4.0f;
    settings.maxDepth = 6;
    settings.fovDegrees = 45.0f;
    settings.threadCount = 0;

    RaySceneSnapshot snapshot;
    std::string err;
    const Uint64 t0 = SDL_GetTicks();
    if (!buildRaySceneSnapshot(scene, cameraEntity, settings, snapshot, &err)) {
        std::cerr << "光追场景收集失败: " << err << std::endl;
        return;
    }
    RayImage image = renderRayTrace(snapshot);
    const bool ok = image.savePng(path);
    const Uint64 dt = SDL_GetTicks() - t0;
    std::cout << (ok ? "光追高清图已保存: " : "光追高清图保存失败: ") << path
              << "（1280x960，阴影 24 采样 + AO 24 采样，耗时 " << dt << " ms）" << std::endl;
}

void RayTraceDisplaySystem::draw() {
    if (surface == nullptr || scene == nullptr) return;
    RayRenderSettings settings;
    settings.width = previewWidth;
    settings.height = previewHeight;
    settings.shadowSamples = 4;
    settings.aoSamples = 0; // 实时预览先关 AO 保证交互帧率，按 P 高清图带 AO
    settings.maxDepth = 4;
    settings.fovDegrees = 45.0f;
    settings.threadCount = 0;

    RaySceneSnapshot snapshot;
    std::string err;
    if (!buildRaySceneSnapshot(scene, cameraEntity, settings, snapshot, &err)) {
        return;
    }
    const auto& sp = snapshot.settings;
    if (hasLastCam && glm::length(sp.cameraPos - lastCamPos) < 1e-4f &&
        glm::length(sp.cameraForward - lastCamFwd) < 1e-4f && glm::length(sp.cameraUp - lastCamUp) < 1e-4f) {
        return; // 视角未变化，复用当前 surface（2D 渲染照常）
    }
    lastCamPos = sp.cameraPos;
    lastCamFwd = sp.cameraForward;
    lastCamUp = sp.cameraUp;
    hasLastCam = true;
    const Uint64 t0 = SDL_GetTicks();
    RayImage img = renderRayTrace(snapshot);
    lastMs = static_cast<float>(SDL_GetTicks() - t0);

    for (int y = 0; y < previewHeight; ++y) {
        uint32_t* dst = reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(surface->pixels) + y * surface->pitch);
        const uint8_t* src = &img.pixels[static_cast<size_t>(y * previewWidth) * 4];
        for (int x = 0; x < previewWidth; ++x) {
            dst[x] = SDL_MapSurfaceRGBA(surface, src[x * 4], src[x * 4 + 1], src[x * 4 + 2], 255);
        }
    }
}

RayTraceGalleryScene::RayTraceGalleryScene(RayTraceDisplaySystem* displaySystem,
                                           SdlGpuRenderSystem* renderSystem,
                                           CameraControlSystem* cameraControlSystem) {
    Entity rtCam = 0;
    buildRayTraceGalleryContent(this, rtCam);

    // 系统顺序：相机控制先更新视角 -> 光追绘制更新 surface(draw_order 0) -> GPU 2D pass 画全屏精灵(draw_order 10)
    ecs::ExecutionOrders cameraOrders;
    cameraOrders.fixed_update_order = 5;
    ecs::ExecutionOrders displayOrders;
    displayOrders.draw_order = 0;
    ecs::ExecutionOrders renderOrders;
    renderOrders.draw_order = 10;
    ecs::addSystem(this, cameraControlSystem, cameraOrders);
    ecs::addSystem(this, displaySystem, displayOrders);
    ecs::addSystem(this, renderSystem, renderOrders);

    // 上屏 2D 精灵：不填自定义 mesh，Render2DPass 用 surface 尺寸生成 [-w/2..w/2] 居中四边形
    Entity sprite = ecs::createEntity(this);
    ecs::setComponent<ecs::Enabled>(this, sprite, ecs::Enabled{true});
    ecs::setComponent<Transform2DComp>(this, sprite, Transform2DComp{});

    Entity cam2d = ecs::createEntity(this);
    ecs::setComponent<ecs::Enabled>(this, cam2d, ecs::Enabled{true});
    ecs::setComponent<Transform2DComp>(this, cam2d, Transform2DComp{});
    ecs::setComponent<Camera2DComp>(this, cam2d, {640.0f, 480.0f, "swapchain"});

    Drawable2DFlag flag{};
    flag.z_order = 0;
    flag.material.passRecipeMap["2dprocess"] = SoftRecipe{"texture", {255, 255, 255, 255}, displaySystem->displaySurface()};
    ecs::setComponent<Drawable2DFlag>(this, sprite, flag);

    cameraControlSystem->camera = rtCam;
    displaySystem->setCamera(rtCam);
}

RayTraceGalleryScene::~RayTraceGalleryScene() {
    std::cout << "析构RayTraceGalleryScene" << std::endl;
}
