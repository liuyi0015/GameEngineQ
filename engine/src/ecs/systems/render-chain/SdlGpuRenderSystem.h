//
// Created by XL0002 on 2026/9/15.
//

#ifndef GAMEENGINEQ_SDLGPU_RENDERSYSTEM_H
#define GAMEENGINEQ_SDLGPU_RENDERSYSTEM_H
#include <string>
#include <unordered_map>

#include "DrawableGPUMesh.h"
#include "Upload2DPass.h"
#include "Upload3DPass.h"
#include "../../System.h"
#include "../../Entity.h"
#include "SDL3/SDL_gpu.h"

class Render2DPass;
class Render3DPass;
class SdlGpuRenderSystem: public ecs::System {
private:
    SDL_GPUDevice* device;
    SDL_Window *window;
    Render2DPass* render2dPass=nullptr;
    Render3DPass* render3dPass=nullptr;
    Upload2DPass* upload2dPass=nullptr;
    Upload3DPass* upload3dPass=nullptr;
    //保存场景的顶点数据布局
    std::unordered_map<Entity, DrawableGPUMesh> drawable2dMeshes;
    std::unordered_map<Entity, DrawableGPUMesh> drawableMeshes;

    std::unordered_map<std::string, SDL_GPUTexture*> targets;
public:
    explicit SdlGpuRenderSystem();
    void start() override;
    void update(double deltaTime) override{};
    void fixed_update(double deltaTime) override{};
    void draw() override;
};

#endif //GAMEENGINEQ_SDLGPU_RENDERSYSTEM_H
