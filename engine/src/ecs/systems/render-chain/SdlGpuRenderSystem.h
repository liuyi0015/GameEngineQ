//
// Created by XL0002 on 2026/9/15.
//

#ifndef GAMEENGINEQ_SDLGPU_RENDERSYSTEM_H
#define GAMEENGINEQ_SDLGPU_RENDERSYSTEM_H
#include <string>
#include <unordered_map>

#include "DrawableGPUMesh.h"
#include "Upload3DPass.h"
#include "../../System.h"
#include "../../Entity.h"
#include "SDL3/SDL_gpu.h"

class Render2DPass;
class Render3DPass;
class SdlGpuRenderSystem: public ecs::System {
private:
    SDL_GPUDevice* device=nullptr;
    SDL_Window *window=nullptr;
    Render2DPass* render2dPass=nullptr;
    Render3DPass* render3dPass=nullptr;
    Upload3DPass* upload3dPass=nullptr;
    // 2D 改用共享单位四边形，不再为每个实体预存网格缓冲；这里仅保留 3D 网格映射。
    std::unordered_map<Entity, DrawableGPUMesh> drawableMeshes;

    std::unordered_map<std::string, SDL_GPUTexture*> targets;
public:
    explicit SdlGpuRenderSystem();
    ~SdlGpuRenderSystem() override;
    void start() override;
    void update(double deltaTime) override{};
    void fixed_update(double deltaTime) override{};
    void draw() override;
    // 只读诊断：指针仅在下一次 GPU 网格同步前有效，调用方不得缓存或修改。
    [[nodiscard]] const DrawableGPUMesh* findDrawableMesh(Entity entity) const;
};

#endif //GAMEENGINEQ_SDLGPU_RENDERSYSTEM_H
