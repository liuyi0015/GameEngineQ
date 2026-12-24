#ifndef GAMEENGINEQ_RENDER2DPASS_H
#define GAMEENGINEQ_RENDER2DPASS_H

#include <unordered_map>

#include "DrawableGPUMesh.h"
#include "../../Entity.h"
#include "SDL3/SDL_gpu.h"
#include "SDL3/SDL_surface.h"

namespace ecs {
    class Scene;
}

class Render2DPass {
private:
    struct TextureEntry {
        SDL_GPUTexture* texture = nullptr;
        SDL_Surface* source = nullptr;
        int width = 0;
        int height = 0;
    };

    SDL_GPUDevice* device;
    SDL_Window* window;
    SDL_GPUGraphicsPipeline* pipeline = nullptr;
    SDL_GPUSampler* sampler = nullptr;
    std::unordered_map<Entity, TextureEntry> textures;

    SDL_GPUTexture* ensureTexture(Entity entity, SDL_Surface* surface);

public:
    Render2DPass(SDL_GPUDevice* device, SDL_Window* window);
    ~Render2DPass();

    void draw(ecs::Scene* scene, SDL_GPUTexture* targetTexture, SDL_GPUCommandBuffer* commandBuffer,
              const std::unordered_map<Entity, DrawableGPUMesh>& drawableMeshes);
};

#endif // GAMEENGINEQ_RENDER2DPASS_H
