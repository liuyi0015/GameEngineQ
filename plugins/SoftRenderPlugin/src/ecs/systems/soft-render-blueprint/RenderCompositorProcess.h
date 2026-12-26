//
// Created by abc17 on 2026/8/12.
//

#ifndef GAMEENGINE_RENDERCOMPOSITOR_H
#define GAMEENGINE_RENDERCOMPOSITOR_H
#include <vector>

#include "ecs/System.h"
#include "renderer/soft-render/GpuSimulator.h"
#include "core/Context.hpp"
#include "ecs/systems/soft-render-blueprint/RenderContext.h"
struct VertexCompose {
    glm::vec2 pos;// ndc
    glm::vec2 uv;
};
struct UniformCompositor:Uniform {
    // 合成器用的借用贴图缓冲（非拥有，生命周期由 RenderCompositorProcess / SoftRenderSystem 管理，禁止在此 delete）
    std::vector<ColorBuffer*>textures;
};


class RenderCompositorProcess{
private:
    SoftGPU* gpu;
    RenderContext* renderContext;
    ColorBuffer* target;
    std::size_t vert_buffer_index;
    std::size_t index_buffer_index;
    std::size_t uniform_buffer_index;

public:
    explicit RenderCompositorProcess(RenderContext* renderContext,ColorBuffer* target, SoftGPU *gpu)
    :   renderContext(renderContext),target(target), gpu(gpu){
    }

    std::vector<ColorBuffer*> srcs;

    void registerPipelines() ;
    void initBuffers();
    void uploadData();
    void draw();
    void endFrame();
};


#endif //GAMEENGINE_RENDERCOMPOSITOR_H
