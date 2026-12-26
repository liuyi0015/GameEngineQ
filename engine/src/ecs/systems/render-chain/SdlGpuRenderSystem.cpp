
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

    device=SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV,true,"vulkan");
    assert(device!=nullptr);
    window=ApplicationContext::getInstance().get<SDL_Window*>("window");
    SDL_ClaimWindowForGPUDevice(device,window);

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

void SdlGpuRenderSystem::start() {
    assert(scene!=nullptr);
    upload3dPass->uploadData(scene, drawableMeshes);
}
void SdlGpuRenderSystem::draw() {
    assert(scene!=nullptr);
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

    // 当前每个场景使用对应类型的摄像机；分别接入 2D、3D Pass。
    const auto cameras2d = ecs::searchEntity<Camera2DComp>(scene);
    if (!cameras2d.empty()) {
        render2dPass->draw(scene, swapchainTexture, commandBuffer);
    }
    const auto cameras3d = ecs::searchEntity<Camera3DComp>(scene);
    if (!cameras3d.empty()) {
        render3dPass->draw(scene, swapchainTexture, commandBuffer, drawableMeshes, cameras3d.front());
    }

    SDL_SubmitGPUCommandBuffer(commandBuffer);
}
