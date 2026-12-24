#ifndef GAMEENGINEQ_UPLOAD2DPASS_H
#define GAMEENGINEQ_UPLOAD2DPASS_H

#include <unordered_map>

#include "DrawableGPUMesh.h"
#include "../../Entity.h"
#include "SDL3/SDL_gpu.h"

namespace ecs {
    class Scene;
}

class Upload2DPass {
private:
    SDL_GPUDevice* device;

public:
    explicit Upload2DPass(SDL_GPUDevice* device) : device(device) {}

    void uploadData(ecs::Scene* scene, std::unordered_map<Entity, DrawableGPUMesh>& drawableMeshes);
};

#endif // GAMEENGINEQ_UPLOAD2DPASS_H
