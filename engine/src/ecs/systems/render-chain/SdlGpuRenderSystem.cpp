
//
// Created by XL0002 on 2026/9/29.
//

#include "Render2DPass.h"
#include "Render3DPass.h"
#include "SdlGpuRenderSystem.h"
#include "../../../ecs/comps/RenderComponents.h"
#include "../../Util.h"
#include <cassert>
#include <iostream>
#include <SDL3/SDL.h>

#include "../../../core/Context.hpp"
SdlGpuRenderSystem::SdlGpuRenderSystem() {
    try {
        window = ApplicationContext::getInstance().get<SDL_Window*>("window");
    } catch (const std::exception&) {
        window = nullptr;
    }
    if (window != nullptr) {
        device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, true, "vulkan");
    }
    // 无 Vulkan 驱动、无窗口（无头/dummy 视频驱动）或窗口无法绑定交换链时，不崩溃：
    // 保持 device=nullptr，不创建渲染 Pass，start/draw 直接跳过，逻辑循环照常运行。
    if (device == nullptr || !SDL_ClaimWindowForGPUDevice(device, window)) {
        std::cerr << "[SdlGpuRenderSystem] GPU 渲染不可用（" << SDL_GetError()
                  << "），降级为无渲染模式，逻辑与更新循环继续运行。" << std::endl;
        if (device != nullptr) {
            SDL_DestroyGPUDevice(device);
            device = nullptr;
        }
        window = nullptr; // 标记当前无可绑定窗口，draw 直接返回
        return;
    }

    // GPU 渲染的垂直同步由交换链 present mode 决定（默认 VSYNC）；读取 Config.VSYNC（由 main 写入上下文，键名 vsync）。
    // VSYNC=0：优先 IMMEDIATE（延迟最低，可能撕裂），不支持则退回 MAILBOX；非 0：VSYNC。
    int vsync = 1;
    try {
        vsync = ApplicationContext::getInstance().get<int>("vsync");
    } catch (const std::exception&) {
        // 未配置时保持默认开启垂直同步
    }
    SDL_GPUPresentMode presentMode = SDL_GPU_PRESENTMODE_VSYNC;
    if (vsync == 0) {
        if (SDL_WindowSupportsGPUPresentMode(device, window, SDL_GPU_PRESENTMODE_IMMEDIATE)) {
            presentMode = SDL_GPU_PRESENTMODE_IMMEDIATE;
        } else if (SDL_WindowSupportsGPUPresentMode(device, window, SDL_GPU_PRESENTMODE_MAILBOX)) {
            presentMode = SDL_GPU_PRESENTMODE_MAILBOX;
        }
    }
    if (!SDL_SetGPUSwapchainParameters(device, window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, presentMode)) {
        std::cerr << "设置 GPU 交换链 present mode 失败：" << SDL_GetError() << std::endl;
    }
    // 同步窗口 surface 的 vsync，覆盖 SoftGPU 构造函数里写死的 SDL_SetWindowSurfaceVSync(window, 1)。
    SDL_SetWindowSurfaceVSync(window, vsync);
    render2dPass=new Render2DPass(device,window);
    render3dPass=new Render3DPass(device,window);
    upload3dPass=new Upload3DPass(device);
}

SdlGpuRenderSystem::~SdlGpuRenderSystem() {
    // 先释放依赖 GPU device 的 Pass 与网格/纹理缓存，最后释放 device。
    delete render2dPass; render2dPass = nullptr;
    delete render3dPass; render3dPass = nullptr;
    delete upload3dPass; upload3dPass = nullptr;
    if (device != nullptr) {
        for (auto& [entity, mesh] : drawableMeshes) {
            (void)entity;
            if (mesh.vertexBuffer != nullptr) SDL_ReleaseGPUBuffer(device, mesh.vertexBuffer);
            if (mesh.indexBuffer != nullptr) SDL_ReleaseGPUBuffer(device, mesh.indexBuffer);
        }
        drawableMeshes.clear();
        SDL_DestroyGPUDevice(device);
        device = nullptr;
    }
}

void SdlGpuRenderSystem::start() {
    assert(scene!=nullptr);
    if (!device || !upload3dPass) return;
    // 跨场景共享本 System 时先释放上一场景的网格缓存（不同场景实体 id 可能重叠，不能混用旧 buffer）
    for (auto& [entity, mesh] : drawableMeshes) {
        (void)entity;
        if (mesh.vertexBuffer != nullptr) SDL_ReleaseGPUBuffer(device, mesh.vertexBuffer);
        if (mesh.indexBuffer != nullptr) SDL_ReleaseGPUBuffer(device, mesh.indexBuffer);
    }
    drawableMeshes.clear();
    upload3dPass->uploadData(scene, drawableMeshes);
}
const DrawableGPUMesh* SdlGpuRenderSystem::findDrawableMesh(Entity entity) const {
    const auto it = drawableMeshes.find(entity);
    return it != drawableMeshes.end() ? &it->second : nullptr;
}


void SdlGpuRenderSystem::draw() {
    if (!device || !window || !render2dPass || !render3dPass) return;
    assert(scene!=nullptr);
    // 每帧渲染前增量同步：支持逻辑帧中运行时 createEntity / destroyEntity 的动态 3D 网格即时显示与释放
    upload3dPass->uploadData(scene, drawableMeshes);
    SDL_GPUCommandBuffer* commandBuffer = SDL_AcquireGPUCommandBuffer(device);
    if (commandBuffer == nullptr) {
        return;
    }

    unsigned int swapchainTextureWidth = 0, swapchainTextureHeight = 0;
    SDL_GPUTexture* swapchainTexture = nullptr;
    if (!SDL_AcquireGPUSwapchainTexture(commandBuffer, window, &swapchainTexture,
                                        &swapchainTextureWidth, &swapchainTextureHeight) ||
        swapchainTexture == nullptr) {
        // 窗口最小化时没有交换链纹理，取消本次命令缓冲区。
        SDL_CancelGPUCommandBuffer(commandBuffer);
        targets["swapchain"] = nullptr;
        return;
    }
    targets["swapchain"] = swapchainTexture;

    // 摄像机驱动 Pass：纯 2D 场景照旧只跑 2D（CLEAR）；3D 场景先画 3D（CLEAR），若同时存在 2D 相机则用 LOAD 叠加 2D HUD。
    const auto cameras2d = ecs::searchEntity<Camera2DComp>(scene);
    const auto cameras3d = ecs::searchEntity<Camera3DComp>(scene);
    if (!cameras3d.empty()) {
        render3dPass->draw(scene, swapchainTexture, commandBuffer, drawableMeshes, cameras3d.front());
        if (!cameras2d.empty()) {
            render2dPass->draw(scene, swapchainTexture, commandBuffer, false);
        }
    } else if (!cameras2d.empty()) {
        render2dPass->draw(scene, swapchainTexture, commandBuffer, true);
    }

    SDL_SubmitGPUCommandBuffer(commandBuffer);
}
