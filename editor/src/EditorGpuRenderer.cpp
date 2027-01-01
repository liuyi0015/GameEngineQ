#include "EditorGpuRenderer.h"

#include <stdexcept>
#include <string>

#include <SDL3/SDL.h>
#include <imgui.h>
#include <backends/imgui_impl_sdlgpu3.h>

#include "ecs/systems/render-chain/Render3DPass.h"
#include "ecs/systems/render-chain/Upload3DPass.h"

namespace {
std::runtime_error sdlError(const std::string& action) {
    return std::runtime_error(action + ": " + SDL_GetError());
}
}

EditorGpuRenderer::~EditorGpuRenderer() {
    shutdown();
}

void EditorGpuRenderer::initialize(SDL_Window* window) {
    if (device_ != nullptr) throw std::runtime_error("编辑器 GPU 渲染器已初始化");
    if (window == nullptr) throw std::runtime_error("编辑器窗口为空");
    window_ = window;
    device_ = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, true, "vulkan");
    if (device_ == nullptr) throw sdlError("创建 Vulkan GPU device 失败");
    if (!SDL_ClaimWindowForGPUDevice(device_, window_)) {
        shutdown();
        throw sdlError("编辑器窗口绑定 GPU device 失败");
    }
    if (!SDL_SetGPUSwapchainParameters(device_, window_, SDL_GPU_SWAPCHAINCOMPOSITION_SDR,
                                       SDL_GPU_PRESENTMODE_VSYNC)) {
        shutdown();
        throw sdlError("设置编辑器交换链失败");
    }
    colorFormat_ = SDL_GetGPUSwapchainTextureFormat(device_, window_);
    if (colorFormat_ == SDL_GPU_TEXTUREFORMAT_INVALID) {
        shutdown();
        throw sdlError("获取编辑器交换链格式失败");
    }

    SDL_GPUSamplerCreateInfo samplerInfo{};
    samplerInfo.min_filter = SDL_GPU_FILTER_LINEAR;
    samplerInfo.mag_filter = SDL_GPU_FILTER_LINEAR;
    samplerInfo.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    samplerInfo.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    samplerInfo.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    samplerInfo.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sceneSampler_ = SDL_CreateGPUSampler(device_, &samplerInfo);
    if (sceneSampler_ == nullptr) {
        shutdown();
        throw sdlError("创建场景纹理采样器失败");
    }

    // Pass 与上传器必须先于 device 释放；shutdown 按反向依赖顺序手动清理。
    render3dPass_ = new Render3DPass(device_, window_);
    upload3dPass_ = new Upload3DPass(device_);
    sceneBinding_.sampler = sceneSampler_;
}

void EditorGpuRenderer::releaseMeshes() {
    if (device_ == nullptr) {
        drawableMeshes_.clear();
        return;
    }
    for (auto& [entity, mesh] : drawableMeshes_) {
        (void)entity;
        if (mesh.vertexBuffer != nullptr) SDL_ReleaseGPUBuffer(device_, mesh.vertexBuffer);
        if (mesh.indexBuffer != nullptr) SDL_ReleaseGPUBuffer(device_, mesh.indexBuffer);
    }
    drawableMeshes_.clear();
}

void EditorGpuRenderer::shutdown() {
    if (commandBuffer_ != nullptr) {
        SDL_CancelGPUCommandBuffer(commandBuffer_);
        commandBuffer_ = nullptr;
        swapchainTexture_ = nullptr;
    }
    if (device_ != nullptr) SDL_WaitForGPUIdle(device_);

    releaseMeshes();
    delete upload3dPass_;
    upload3dPass_ = nullptr;
    delete render3dPass_;
    render3dPass_ = nullptr;

    if (device_ != nullptr && sceneTexture_ != nullptr) SDL_ReleaseGPUTexture(device_, sceneTexture_);
    sceneTexture_ = nullptr;
    sceneTextureWidth_ = sceneTextureHeight_ = 0;
    if (device_ != nullptr && sceneSampler_ != nullptr) SDL_ReleaseGPUSampler(device_, sceneSampler_);
    sceneSampler_ = nullptr;
    sceneBinding_ = {};

    if (device_ != nullptr && window_ != nullptr) SDL_ReleaseWindowFromGPUDevice(device_, window_);
    if (device_ != nullptr) SDL_DestroyGPUDevice(device_);
    device_ = nullptr;
    window_ = nullptr;
    colorFormat_ = SDL_GPU_TEXTUREFORMAT_INVALID;
}

bool EditorGpuRenderer::beginFrame() {
    if (device_ == nullptr || window_ == nullptr || commandBuffer_ != nullptr) return false;
    commandBuffer_ = SDL_AcquireGPUCommandBuffer(device_);
    if (commandBuffer_ == nullptr) return false;
    Uint32 width = 0;
    Uint32 height = 0;
    if (!SDL_AcquireGPUSwapchainTexture(commandBuffer_, window_, &swapchainTexture_, &width, &height) ||
        swapchainTexture_ == nullptr || width == 0 || height == 0) {
        cancelFrame();
        return false;
    }
    frameWidth_ = static_cast<int>(width);
    frameHeight_ = static_cast<int>(height);
    ensureSceneTexture(frameWidth_, frameHeight_);
    return sceneTexture_ != nullptr;
}

void EditorGpuRenderer::cancelFrame() {
    if (commandBuffer_ != nullptr) SDL_CancelGPUCommandBuffer(commandBuffer_);
    commandBuffer_ = nullptr;
    swapchainTexture_ = nullptr;
}

void EditorGpuRenderer::ensureSceneTexture(int width, int height) {
    if (sceneTexture_ != nullptr && sceneTextureWidth_ == width && sceneTextureHeight_ == height) return;
    if (sceneTexture_ != nullptr) SDL_ReleaseGPUTexture(device_, sceneTexture_);
    sceneTexture_ = nullptr;
    sceneBinding_.texture = nullptr;

    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = colorFormat_;
    info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = static_cast<Uint32>(width);
    info.height = static_cast<Uint32>(height);
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    sceneTexture_ = SDL_CreateGPUTexture(device_, &info);
    if (sceneTexture_ == nullptr) throw sdlError("创建编辑器 GPU 场景纹理失败");
    sceneTextureWidth_ = width;
    sceneTextureHeight_ = height;
    sceneBinding_.texture = sceneTexture_;
    sceneBinding_.sampler = sceneSampler_;
}

SDL_GPUTextureSamplerBinding* EditorGpuRenderer::sceneBinding() {
    return sceneTexture_ == nullptr ? nullptr : &sceneBinding_;
}

void EditorGpuRenderer::renderScene(ecs::Scene* scene, Entity camera) {
    if (commandBuffer_ == nullptr || sceneTexture_ == nullptr || scene == nullptr) return;
    upload3dPass_->uploadData(scene, drawableMeshes_);
    render3dPass_->draw(scene, sceneTexture_, commandBuffer_, drawableMeshes_, camera);
}

void EditorGpuRenderer::presentImGui(ImDrawData* drawData) {
    if (commandBuffer_ == nullptr || swapchainTexture_ == nullptr || drawData == nullptr) return;

    // 上传 UI 顶点/索引必须在任何 render pass 之外调用。
    Imgui_ImplSDLGPU3_PrepareDrawData(drawData, commandBuffer_);

    SDL_GPUColorTargetInfo target{};
    target.texture = swapchainTexture_;
    target.clear_color = {0.06f, 0.07f, 0.09f, 1.0f};
    target.load_op = SDL_GPU_LOADOP_CLEAR;
    target.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* renderPass = SDL_BeginGPURenderPass(commandBuffer_, &target, 1, nullptr);
    if (renderPass == nullptr) {
        cancelFrame();
        throw sdlError("开始编辑器 UI render pass 失败");
    }
    ImGui_ImplSDLGPU3_RenderDrawData(drawData, commandBuffer_, renderPass);
    SDL_EndGPURenderPass(renderPass);
    if (!SDL_SubmitGPUCommandBuffer(commandBuffer_)) {
        commandBuffer_ = nullptr;
        swapchainTexture_ = nullptr;
        throw sdlError("提交编辑器 GPU 帧失败");
    }
    commandBuffer_ = nullptr;
    swapchainTexture_ = nullptr;
}
