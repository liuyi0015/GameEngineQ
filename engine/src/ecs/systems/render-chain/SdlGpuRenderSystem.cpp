
//
// Created by XL0002 on 2026/9/29.
//

#include "Render2DPass.h"
#include "Render3DPass.h"
#include "SdlGpuRenderSystem.h"
#include "../../../ecs/comps/RenderComponents.h"
#include "../../Util.h"
#include <cassert>

#include "../../../core/Context.hpp"
SdlGpuRenderSystem::SdlGpuRenderSystem() {

    device=SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV,true,"vulkan");
    assert(device!=nullptr);
    window=ApplicationContext::getInstance().get<SDL_Window*>("window");
    SDL_ClaimWindowForGPUDevice(device,window);
    render2dPass=new Render2DPass(device,window);
    render3dPass=new Render3DPass(device,window);
    upload2dPass=new Upload2DPass(device);
    upload3dPass=new Upload3DPass(device);
}

void SdlGpuRenderSystem::start() {
    assert(scene!=nullptr);
    upload2dPass->uploadData(scene, drawable2dMeshes);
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
        render2dPass->draw(scene, swapchainTexture, commandBuffer, drawable2dMeshes);
    }
    const auto cameras3d = ecs::searchEntity<Camera3DComp>(scene);
    if (!cameras3d.empty()) {
        render3dPass->draw(scene, swapchainTexture, commandBuffer, drawableMeshes, cameras3d.front());
    }

    SDL_SubmitGPUCommandBuffer(commandBuffer);
}
