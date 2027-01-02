//
// Created by XL0002 on 2026/9/15.
//

#include "ecs/systems/soft-render-blueprint/SoftRenderSystem.h"

#include "ecs/systems/soft-render-blueprint/Render3DProcess.h"
#include "ecs/systems/soft-render-blueprint/RenderComponents.h"
#include "ecs/Util.h"
#include "core/Context.hpp"
#include "ecs/comps/RenderComponents.h"

SoftRenderSystem::SoftRenderSystem()
    : SoftRenderSystem(ApplicationContext::getInstance().get<SDL_Window*>("window")) {
}

SoftRenderSystem::SoftRenderSystem(SDL_Window* window, int offscreenWidth, int offscreenHeight) {
    initProcesses(window, offscreenWidth, offscreenHeight);
}

void SoftRenderSystem::initProcesses(SDL_Window* window, int fallbackW, int fallbackH) {
    gpu = new SoftGPU(window, fallbackW, fallbackH);
    renderContext = new RenderContext();
    render2dProcess = new Render2DProcess(renderContext, gpu);
    render3dProcess = new Render3DProcess(renderContext, gpu);
    renderCompositorProcess = new RenderCompositorProcess(renderContext, gpu->swapchain_texture, gpu);

    render2dProcess->initBuffers();
    render2dProcess->registerPipelines();

    render3dProcess->initBuffers();
    render3dProcess->registerPipelines();

    renderCompositorProcess->initBuffers();
    renderCompositorProcess->registerPipelines();
}

SoftRenderSystem::~SoftRenderSystem() {
    delete render2dProcess;
    delete render3dProcess;
    delete renderCompositorProcess;
    delete renderContext;
    delete gpu; // gpu 析构释放 swapchain_texture、pipelines_mapping 与底层缓冲

    for (auto& [name, target] : targets) {
        (void)name;
        delete target;
    }
    targets.clear();
}

ColorBuffer* SoftRenderSystem::renderTarget(const std::string& name) const {
    const auto it = targets.find(name);
    return it != targets.end() ? it->second : nullptr;
}

bool SoftRenderSystem::saveFramePng(const std::string& path) const {
    return gpu->swapchain_texture != nullptr && gpu->swapchain_texture->savePng(path);
}

void SoftRenderSystem::start() {
}

void SoftRenderSystem::draw() {
    drawFrame(true);
}

void SoftRenderSystem::drawFrame(bool presentWindow) {
    renderCompositorProcess->srcs.clear();
    //2d
    render2dProcess->uploadData(scene);
    for (Entity camera2d : ecs::searchEntity<Camera2DComp>(scene)) {
        auto* camera = ecs::getComponentPtr<Camera2DComp>(scene, camera2d);
        if (camera == nullptr) {
            continue;
        }
        const std::string targetName = camera->targetName.empty() ? "default2d" : camera->targetName;
        ColorBuffer*& target = targets[targetName];
        const int w = static_cast<int>(camera->captureWidth);
        const int h = static_cast<int>(camera->captureHeight);
        if (target == nullptr || target->width != w || target->height != h) {
            delete target;
            target = new ColorBuffer(w > 0 ? w : 1, h > 0 ? h : 1);
        }
        renderCompositorProcess->srcs.push_back(target);
        render2dProcess->draw(scene, target, camera2d);
    }
    render2dProcess->endFrame();
    //3d
    render3dProcess->uploadData(scene);
    for (Entity camera3d : ecs::searchEntity<Camera3DComp>(scene)) {
        auto* camera = ecs::getComponentPtr<Camera3DComp>(scene, camera3d);
        if (camera == nullptr) {
            continue;
        }
        const std::string targetName = camera->targetName.empty() ? "default3d" : camera->targetName;
        ColorBuffer*& target = targets[targetName];
        const int w = gpu->swapchain_texture->width;
        const int h = gpu->swapchain_texture->height;
        if (target == nullptr || target->width != w || target->height != h) {
            delete target;
            target = new ColorBuffer(w, h);
        }
        renderCompositorProcess->srcs.push_back(target);
        render3dProcess->draw(scene, target, camera3d);
    }
    render3dProcess->endFrame();

    // 合成：当没有任何相机 target 时，只清空合成目标为黑底，避免残留旧帧
    renderCompositorProcess->uploadData();
    renderCompositorProcess->draw();
    renderCompositorProcess->endFrame();

    if (presentWindow) gpu->present();
}
