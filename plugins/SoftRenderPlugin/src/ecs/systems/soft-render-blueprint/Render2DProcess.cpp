//
// Created by XL0002 on 2026/7/22.
//

#include "ecs/systems/soft-render-blueprint/Render2DProcess.h"

#include <algorithm>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <vector>

#include "ecs/systems/soft-render-blueprint/Shaders.h"
#include "ecs/systems/soft-render-blueprint/RenderComponents.h"
#include "ecs/Util.h"
#include "renderer/soft-render/GpuSimulator.h"
#include "transform/transform2d/Transform2D.h"
#include "ecs/util/TransformSceneUtil.h"
#include "transform/transform2d/Transform2DUtil.h"
#include "ecs/comps/RenderComponents.h"
#include "ecs/systems/render-chain/MaterialShaderUtil.h"

namespace {
    const SoftRecipe* find2DRecipe(const Drawable2DFlag* drawable) {
        if (drawable == nullptr) return nullptr;
        const auto it = drawable->material.passRecipeMap.find("2dprocess");
        if (it != drawable->material.passRecipeMap.end()) {
            if (const auto* r = std::any_cast<SoftRecipe>(&it->second)) return r;
        }
        for (const auto& [key, value] : drawable->material.passRecipeMap) {
            (void)key;
            if (const auto* r = std::any_cast<SoftRecipe>(&value)) return r;
        }
        return nullptr;
    }

    bool is2DEnabled(ecs::Scene* scene, Entity entity) {
        const auto* enabled = ecs::getComponentPtr<ecs::Enabled>(scene, entity);
        return enabled == nullptr || enabled->value;
    }

    bool readWireframe2D(const Material& material) {
        const auto it = material.passRecipeMap.find("wireframe");
        if (it == material.passRecipeMap.end()) return false;
        const auto* flag = std::any_cast<bool>(&it->second);
        return flag != nullptr && *flag;
    }
}

void Render2DProcess::initBuffers() {
    gpu->vert_buffers.push_back(new VertexBuffer());
    vert_buffer_index = gpu->vert_buffers.size() - 1;
    gpu->index_buffers.push_back(new IndiceBuffer());
    index_buffer_index = gpu->index_buffers.size() - 1;
    gpu->uniform_buffers.push_back(new UniformBuffer());
    uniform_buffer_index = gpu->uniform_buffers.size() - 1;
}

void Render2DProcess::registerPipelines() {
    // 与 GPU 2D shader_pipeline 同名注册；每个 key 独立 new 实例，避免析构双重释放
    gpu->pipelines_mapping["texture"] = new Default2DShader();
    gpu->pipelines_mapping["2d_pipeline"] = new Default2DShader(); // 历史别名兼容
    gpu->pipelines_mapping["2d_tint"] = new Tint2DShader();
    gpu->pipelines_mapping["2d_grayscale"] = new Grayscale2DShader();
    gpu->pipelines_mapping["2d_flash"] = new Flash2DShader();
}

Render2DProcess::~Render2DProcess() {
    for (auto& [surf, cb] : textureCache) {
        (void)surf;
        delete cb;
    }
    textureCache.clear();
}

ColorBuffer* Render2DProcess::getCachedTexture(SDL_Surface* surface) {
    if (surface == nullptr) return nullptr;
    if (const auto it = textureCache.find(surface); it != textureCache.end()) {
        return it->second;
    }
    auto* cb = new ColorBuffer(surface);
    textureCache.emplace(surface, cb);
    return cb;
}

void Render2DProcess::uploadData(ecs::Scene* scene) {
    const auto cameras = ecs::searchEntity<Camera2DComp>(scene);
    if (cameras.empty()) return;
    Entity camera = cameras[0];

    renderContext->vertOffsets.clear();
    renderContext->indexOffsets.clear();
    renderContext->vertCounts.clear();
    renderContext->indexCounts.clear();
    renderContext->uniformOffsets.clear();

    // 清理本帧已无实体引用的缓存贴图，防旧 surface 指针泄漏或误复用
    std::unordered_set<SDL_Surface*> usedSurfaces;
    for (const auto entity : ecs::getEntities<Drawable2DFlag>(scene)) {
        const auto* d = ecs::getComponentPtr<Drawable2DFlag>(scene, entity);
        const auto* recipe = find2DRecipe(d);
        if (recipe != nullptr && recipe->surface != nullptr) usedSurfaces.insert(recipe->surface);
    }
    for (auto it = textureCache.begin(); it != textureCache.end();) {
        if (!usedSurfaces.contains(it->first)) {
            delete it->second;
            it = textureCache.erase(it);
        } else {
            ++it;
        }
    }

    for (const auto entity : ecs::getEntities<Drawable2DFlag>(scene)) {
        if (!is2DEnabled(scene, entity)) continue;
        auto* drawableFlag = ecs::getComponentPtr<Drawable2DFlag>(scene, entity);
        if (drawableFlag == nullptr) continue;

        const std::string pipelineName = resolveShaderPipelineName(drawableFlag->material, "texture");
        const SoftRecipe* recipe = find2DRecipe(drawableFlag);
        SDL_Surface* texture = recipe != nullptr ? recipe->surface : nullptr;

        // 上传顶点：有自定义 mesh 用 mesh；无 mesh 时按 GPU Render2DPass 同一套“中心矩形”约定补单位四边形
        renderContext->vertOffsets[entity] = gpu->vert_buffers[this->vert_buffer_index]->vertices.size();
        renderContext->indexOffsets[entity] = gpu->index_buffers[this->index_buffer_index]->indices.size();

        if (!drawableFlag->mesh.vertices.empty()) {
            renderContext->vertCounts[entity] = drawableFlag->mesh.vertices.size();
            for (const auto& vertice : drawableFlag->mesh.vertices) {
                gpu->vert_buffers[this->vert_buffer_index]->vertices.push_back(vertice);
            }
            renderContext->indexCounts[entity] = drawableFlag->mesh.indices.size();
            for (const auto& index : drawableFlag->mesh.indices) {
                gpu->index_buffers[this->index_buffer_index]->indices.push_back(index);
            }
        } else {
            const float w = texture != nullptr ? static_cast<float>(texture->w) : 32.0f;
            const float h = texture != nullptr ? static_cast<float>(texture->h) : 32.0f;
            const float minX = -w * 0.5f, maxX = w * 0.5f, minY = -h * 0.5f, maxY = h * 0.5f;
            // 坐标 Y 向上为正（与 Shape2DBuilder::createRect 一致）：左上 uv(0,0) 对应 pos(minX, maxY)
            VertexAttrib2D vs[4] = {
                {{minX, maxY}, {0.0f, 0.0f}, {1, 1, 1, 1}},
                {{maxX, maxY}, {1.0f, 0.0f}, {1, 1, 1, 1}},
                {{maxX, minY}, {1.0f, 1.0f}, {1, 1, 1, 1}},
                {{minX, minY}, {0.0f, 1.0f}, {1, 1, 1, 1}},
            };
            renderContext->vertCounts[entity] = 4;
            for (const auto& v : vs) gpu->vert_buffers[this->vert_buffer_index]->vertices.push_back(v);

            renderContext->indexCounts[entity] = 2;
            gpu->index_buffers[this->index_buffer_index]->indices.push_back({0, 1, 2});
            gpu->index_buffers[this->index_buffer_index]->indices.push_back({0, 2, 3});
        }

        auto* transformComp = ecs::getComponentPtr<Transform2DComp>(scene, entity);
        auto* cameraComp = ecs::getComponentPtr<Camera2DComp>(scene, camera);
        auto* cameraTransformComp = ecs::getComponentPtr<Transform2DComp>(scene, camera);
        if (transformComp == nullptr || cameraComp == nullptr || cameraTransformComp == nullptr) {
            throw std::runtime_error("Render2DProcess: 实体或相机缺少 Transform2DComp / Camera2DComp");
        }
        auto cameraWorldTransform = TransformSceneUtil::computeLocalToWorldTransform(*cameraTransformComp, scene);
        auto worldTransform = TransformSceneUtil::computeLocalToWorldTransform(*transformComp, scene);
        auto modelMatrix = Transform2DUtil::transformToMatrix(worldTransform);
        auto viewMatrix = Transform2DUtil::getReverseTransformToMatrix(cameraWorldTransform);
        const float clipW = cameraComp->captureWidth;
        const float clipH = cameraComp->captureHeight;
        auto projectMatrix = glm::mat3(2.0f / clipW, 0, 0, 0, 2.0f / clipH, 0, 0, 0, 1);

        auto* uniform = new Uniform2D();
        uniform->mvpMatrix = projectMatrix * viewMatrix * modelMatrix;
        uniform->texture = getCachedTexture(texture); // 借用缓存，不在 Uniform 析构时删除
        uniform->fragParams = resolveFragParams(drawableFlag->material, defaultSoftFragParams(pipelineName));

        gpu->uniform_buffers[this->uniform_buffer_index]->uniforms.push_back(uniform);
        renderContext->uniformOffsets[entity] = gpu->uniform_buffers[this->uniform_buffer_index]->uniforms.size() - 1;
    }
}

void Render2DProcess::draw(ecs::Scene* scene, ColorBuffer* target, Entity camera) {
    (void)camera;
    std::vector<std::pair<int, Entity>> drawableEntities;
    for (const auto entity : ecs::getEntities<Drawable2DFlag>(scene)) {
        auto* drawableFlag = ecs::getComponentPtr<Drawable2DFlag>(scene, entity);
        if (drawableFlag != nullptr && is2DEnabled(scene, entity) &&
            renderContext->uniformOffsets.count(entity) > 0) {
            drawableEntities.push_back({drawableFlag->z_order, entity});
        }
    }
    std::stable_sort(drawableEntities.begin(), drawableEntities.end(),
                     [](const auto& a, const auto& b) { return a.first < b.first; });

    RenderPass render_pass{};
    render_pass.cur_target = target;
    render_pass.vert_buffer_offset = this->vert_buffer_index;
    render_pass.index_buffer_offset = this->index_buffer_index;
    render_pass.uniform_buffer_offset = this->uniform_buffer_index;
    render_pass.cur_shader = gpu->pipelines_mapping.at("texture");
    render_pass.depthTest = false; // 2D 与 GPU Pass 一样按 z_order 画家算法叠放，不做深度互挡

    gpu->BeginRenderPass(render_pass);
    for (const auto& [zOrder, entity] : drawableEntities) {
        (void)zOrder;
        auto* drawableFlag = ecs::getComponentPtr<Drawable2DFlag>(scene, entity);
        if (drawableFlag == nullptr || !is2DEnabled(scene, entity)) continue; // 前置实体逻辑可能已改 Enabled

        const std::string pipelineName = resolveShaderPipelineName(drawableFlag->material, "texture");
        const auto it = gpu->pipelines_mapping.find(pipelineName);
        if (it == gpu->pipelines_mapping.end()) {
            throw std::runtime_error("软渲染 2D 未注册的 shader_pipeline 名称: " + pipelineName);
        }
        gpu->cur_render_pass.cur_shader = it->second;
        gpu->cur_render_pass.edgeMode = readWireframe2D(drawableFlag->material);

        gpu->drawcall(renderContext->indexOffsets.at(entity), renderContext->indexCounts.at(entity),
                      renderContext->vertOffsets.at(entity), renderContext->uniformOffsets.at(entity));
    }
}

void Render2DProcess::endFrame() {
    gpu->vert_buffers[this->vert_buffer_index]->vertices.clear();
    gpu->index_buffers[this->index_buffer_index]->indices.clear();
    for (auto* uniform : gpu->uniform_buffers[this->uniform_buffer_index]->uniforms) {
        delete uniform;
    }
    gpu->uniform_buffers[this->uniform_buffer_index]->uniforms.clear();
}
