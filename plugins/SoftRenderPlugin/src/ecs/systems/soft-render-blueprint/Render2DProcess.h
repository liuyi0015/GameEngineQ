//
// Created by XL0002 on 2026/7/22.
//

#ifndef GAMEENGINE_RENDERSYSTEM_H
#define GAMEENGINE_RENDERSYSTEM_H

#include <unordered_map>
#include <utility>

#include "renderer/soft-render/GpuSimulator.h"
#include "core/Context.hpp"
#include "ecs/BaseComponents.h"
#include "ecs/Entity.h"
#include "ecs/System.h"
#include "ecs/systems/soft-render-blueprint/RenderContext.h"

class Render2DProcess {
private:
    RenderContext* renderContext;
    SoftGPU* gpu;
    std::size_t vert_buffer_index = 0;
    std::size_t index_buffer_index = 0;
    std::size_t uniform_buffer_index = 0;

    // 贴图缓存（非拥有借用给 Uniform）：避免每帧每个实体深拷贝整张 SDL_Surface
    std::unordered_map<SDL_Surface*, ColorBuffer*> textureCache;
    ColorBuffer* getCachedTexture(SDL_Surface* surface);

public:
    explicit Render2DProcess(RenderContext* renderContext, SoftGPU* gpu)
        : renderContext(renderContext), gpu(gpu) {
    }
    ~Render2DProcess();

    void initBuffers();
    void registerPipelines();
    void uploadData(ecs::Scene* scene);
    void draw(ecs::Scene* scene, ColorBuffer* target, Entity camera);
    void endFrame();
};

#endif //GAMEENGINE_RENDERSYSTEM_H
