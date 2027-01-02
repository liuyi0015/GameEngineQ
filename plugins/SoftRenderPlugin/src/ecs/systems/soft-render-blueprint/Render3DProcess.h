//
// Created by XL0002 on 2026/9/16.
//

#ifndef GAMEENGINEQ_RENDER3DPROCESS_H
#define GAMEENGINEQ_RENDER3DPROCESS_H

#include <unordered_map>

#include "renderer/soft-render/GpuSimulator.h"
#include "core/Context.hpp"
#include "ecs/BaseComponents.h"
#include "ecs/Entity.h"
#include "ecs/System.h"
#include "ecs/systems/soft-render-blueprint/RenderContext.h"

class Render3DProcess {
private:
    SoftGPU* gpu;
    RenderContext* renderContext;
    std::size_t vert_buffer_index = 0;
    std::size_t index_buffer_index = 0;
    std::size_t uniform_buffer_index = 0;

    std::unordered_map<SDL_Surface*, ColorBuffer*> textureCache;
    ColorBuffer* getCachedTexture(SDL_Surface* surface);

public:
    explicit Render3DProcess(RenderContext* renderContext, SoftGPU* gpu)
        : renderContext(renderContext), gpu(gpu) {
    }
    ~Render3DProcess();

    std::vector<ColorBuffer*> srcs;

    void registerPipelines();
    void initBuffers();
    void uploadData(ecs::Scene* scene);
    void draw(ecs::Scene* scene, ColorBuffer* target, Entity camera);
    void endFrame();
};

#endif //GAMEENGINEQ_RENDER3DPROCESS_H
