//
// Created by XL0002 on 2026/9/29.
//

#ifndef GAMEENGINEQ_RENDER3DPASS_H
#define GAMEENGINEQ_RENDER3DPASS_H

#include <cstdint>
#include <string>
#include <unordered_map>

#include "SdlGpuRenderSystem.h"
#include "glm/glm.hpp"
#include "SDL3/SDL_gpu.h"

namespace ecs {
    class Scene;
}

struct MVP {
    glm::mat4 model;
    glm::mat4 view;
    glm::mat4 proj;
};

class Render3DPass {
private:
    struct TextureEntry {
        SDL_GPUTexture* texture = nullptr;
        int width = 0;
        int height = 0;
        uint64_t pixelHash = 0;
        uint64_t revision = 0;           // 显式版本号（revision != 0 时生效）
        bool usesExplicitRevision = false;
    };

    SDL_GPUDevice* device;
    SDL_Window* window;
    // 按 Material.passRecipeMap["shader_pipeline"] 懒加载缓存多条 3D 管线（默认 "3d_color"）
    std::unordered_map<std::string, SDL_GPUGraphicsPipeline*> pipelines;
    std::unordered_map<SDL_Surface*, TextureEntry> textures; // 贴图 GPU 缓存（不拥有 SDL_Surface*）
    SDL_GPUSampler* sampler = nullptr;
    SDL_Surface* whiteSurface = nullptr; // 无贴图材质的白图兜底
    SDL_GPUTexture* depthTexture = nullptr;
    Uint32 depthTextureWidth = 0;
    Uint32 depthTextureHeight = 0;
    bool ensureDepthTexture(Uint32 width, Uint32 height);
    SDL_GPUGraphicsPipeline* getOrCreatePipeline(const std::string& name);
    SDL_GPUTexture* ensureTexture(SDL_Surface* surface, uint64_t revision = 0);

public:
    Render3DPass(SDL_GPUDevice* device, SDL_Window* window);
    ~Render3DPass();

    void draw(ecs::Scene* scene, SDL_GPUTexture* targetTexture, SDL_GPUCommandBuffer* commandBuffer, const std::unordered_map<Entity,
              DrawableGPUMesh>
              &drawableMeshes, Entity camera);
};

#endif //GAMEENGINEQ_RENDER3DPASS_H
