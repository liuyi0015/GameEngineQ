#pragma once

#include <string>
#include <unordered_map>

#include <SDL3/SDL_gpu.h>

#include "ecs/Entity.h"
#include "ecs/systems/render-chain/DrawableGPUMesh.h"

struct ImDrawData;
namespace ecs { class Scene; }
class Render3DPass;
class Upload3DPass;

// 编辑器自己的 GPU 渲染上下文：场景 -> 离屏 GPU 纹理 -> ImGui 视口。
// 不做 CPU 回读；ImGui 与场景共享 device，并在一个 command buffer 内顺序提交。
class EditorGpuRenderer {
public:
    EditorGpuRenderer() = default;
    ~EditorGpuRenderer();

    void initialize(SDL_Window* window);
    void shutdown();

    [[nodiscard]] SDL_GPUDevice* device() const { return device_; }
    [[nodiscard]] SDL_GPUTextureFormat colorFormat() const { return colorFormat_; }

    bool beginFrame();
    void cancelFrame();
    SDL_GPUTextureSamplerBinding* sceneBinding();
    void renderScene(ecs::Scene* scene, Entity camera);
    void presentImGui(ImDrawData* drawData);

    [[nodiscard]] int frameWidth() const { return frameWidth_; }
    [[nodiscard]] int frameHeight() const { return frameHeight_; }

private:
    SDL_Window* window_ = nullptr;
    SDL_GPUDevice* device_ = nullptr;
    Render3DPass* render3dPass_ = nullptr;
    Upload3DPass* upload3dPass_ = nullptr;
    std::unordered_map<Entity, DrawableGPUMesh> drawableMeshes_;

    SDL_GPUTexture* sceneTexture_ = nullptr;
    SDL_GPUSampler* sceneSampler_ = nullptr;
    SDL_GPUTextureSamplerBinding sceneBinding_{};
    SDL_GPUTextureFormat colorFormat_ = SDL_GPU_TEXTUREFORMAT_INVALID;
    int sceneTextureWidth_ = 0;
    int sceneTextureHeight_ = 0;

    SDL_GPUCommandBuffer* commandBuffer_ = nullptr;
    SDL_GPUTexture* swapchainTexture_ = nullptr;
    int frameWidth_ = 0;
    int frameHeight_ = 0;

    void ensureSceneTexture(int width, int height);
    void releaseMeshes();
};
