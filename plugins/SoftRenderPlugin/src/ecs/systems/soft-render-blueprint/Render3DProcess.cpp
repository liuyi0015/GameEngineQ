//
// Created by XL0002 on 2026/9/16.
//

#include <cstring>
#include "ecs/systems/soft-render-blueprint/Render3DProcess.h"

#include <stdexcept>
#include <string>
#include <unordered_set>

#include "ecs/systems/soft-render-blueprint/Shaders.h"
#include "ecs/systems/soft-render-blueprint/RenderComponents.h"
#include "ecs/Util.h"
#include "transform/transform3d/Transform3D.h"
#include "transform/transform3d/Transform3DUtil.h"
#include "ecs/util/TransformSceneUtil.h"
#include "ecs/comps/RenderComponents.h"
#include "ecs/systems/render-chain/MaterialShaderUtil.h"
#include "ecs/systems/render-chain/Upload3DPass.h"

namespace {
    const SoftRecipe* find3DRecipe(const Drawable3DFlag* drawable) {
        if (drawable == nullptr) return nullptr;
        const auto it = drawable->material.passRecipeMap.find("3dprocess");
        if (it != drawable->material.passRecipeMap.end()) {
            if (const auto* r = std::any_cast<SoftRecipe>(&it->second)) return r;
        }
        for (const auto& [key, value] : drawable->material.passRecipeMap) {
            (void)key;
            if (const auto* r = std::any_cast<SoftRecipe>(&value)) return r;
        }
        return nullptr;
    }

    bool readWireframe3D(const Material& material) {
        const auto it = material.passRecipeMap.find("wireframe");
        if (it == material.passRecipeMap.end()) return false;
        const auto* flag = std::any_cast<bool>(&it->second);
        return flag != nullptr && *flag;
    }
}

void Render3DProcess::initBuffers() {
    gpu->vert_buffers.push_back(new VertexBuffer());
    vert_buffer_index = gpu->vert_buffers.size() - 1;
    gpu->index_buffers.push_back(new IndiceBuffer());
    index_buffer_index = gpu->index_buffers.size() - 1;
    gpu->uniform_buffers.push_back(new UniformBuffer());
    uniform_buffer_index = gpu->uniform_buffers.size() - 1;
}

void Render3DProcess::registerPipelines() {
    // 与 GPU 3D shader_pipeline 同名注册；每个 key 独立实例防双重释放
    gpu->pipelines_mapping["3d_color"] = new Default3DShader();
    gpu->pipelines_mapping["3d_pipeline"] = new Default3DShader(); // 历史别名兼容
    gpu->pipelines_mapping["3d_lambert"] = new LambertLight3DShader();
    gpu->pipelines_mapping["3d_blinn_phong"] = new BlinnPhongLight3DShader();
    gpu->pipelines_mapping["3d_rim"] = new RimLight3DShader();
    gpu->pipelines_mapping["3d_toon"] = new ToonLight3DShader();
    gpu->pipelines_mapping["3d_fog"] = new FogLight3DShader();
    gpu->pipelines_mapping["3d_normal"] = new NormalDebug3DShader();
    gpu->pipelines_mapping["3d_depth"] = new Depth3DShader();
}

Render3DProcess::~Render3DProcess() {
    for (auto& [surf, cb] : textureCache) {
        (void)surf;
        delete cb;
    }
    textureCache.clear();
}

ColorBuffer* Render3DProcess::getCachedTexture(SDL_Surface* surface) {
    if (surface == nullptr) return nullptr;
    if (const auto it = textureCache.find(surface); it != textureCache.end()) {
        return it->second;
    }
    auto* cb = new ColorBuffer(surface);
    textureCache.emplace(surface, cb);
    return cb;
}

void Render3DProcess::uploadData(ecs::Scene* scene) {
    const auto cameras = ecs::searchEntity<Camera3DComp>(scene);
    if (cameras.empty()) return;
    Entity camera = cameras[0];

    renderContext->vertOffsets.clear();
    renderContext->indexOffsets.clear();
    renderContext->vertCounts.clear();
    renderContext->indexCounts.clear();
    renderContext->uniformOffsets.clear();

    std::unordered_set<SDL_Surface*> usedSurfaces;
    for (const auto entity : ecs::getEntities<Drawable3DFlag>(scene)) {
        const auto* d = ecs::getComponentPtr<Drawable3DFlag>(scene, entity);
        const auto* recipe = find3DRecipe(d);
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

    for (const auto entity : ecs::getEntities<Drawable3DFlag>(scene)) {
        auto* drawableFlag = ecs::getComponentPtr<Drawable3DFlag>(scene, entity);
        if (drawableFlag == nullptr) continue;

        // 上传顶点（与 GPU 侧一致；软渲染 Mesh3D/顶点容器可自带 normal）
        renderContext->vertOffsets[entity] = gpu->vert_buffers[this->vert_buffer_index]->vertices.size();
        if (drawableFlag->mesh.hasPackedVertices()) {
            const auto& pb = drawableFlag->mesh.packedVertices;
            renderContext->vertCounts[entity] = drawableFlag->mesh.vertexCount();
            auto* dst = &gpu->vert_buffers[this->vert_buffer_index]->vertices;
            dst->reserve(dst->size() + renderContext->vertCounts[entity]);
            if (drawableFlag->mesh.packedStride == 48) {
                for (size_t i = 0; i < pb.size(); i += 48) {
                    Vertex3D v{};
                    std::memcpy(&v, pb.data() + i, sizeof(Vertex3D));
                    VertexAttrib3D sv{};
                    sv.pos = v.pos; sv.uv = v.uv; sv.color = v.color; sv.normal = v.normal;
                    dst->emplace_back(sv);
                }
            } else if (drawableFlag->mesh.packedStride == 28) {
                for (size_t i = 0; i < pb.size(); i += 28) {
                    ColorVertex3D v{};
                    std::memcpy(&v, pb.data() + i, sizeof(ColorVertex3D));
                    dst->emplace_back(v);
                }
            } else {
                throw std::runtime_error("Render3DProcess: packedVertices 步长仅支持 28 或 48 字节");
            }
        } else {
            renderContext->vertCounts[entity] = drawableFlag->mesh.vertices.size();
            for (const auto& vertice : drawableFlag->mesh.vertices) {
                gpu->vert_buffers[this->vert_buffer_index]->vertices.push_back(vertice);
            }
        }

        renderContext->indexOffsets[entity] = gpu->index_buffers[this->index_buffer_index]->indices.size();
        renderContext->indexCounts[entity] = drawableFlag->mesh.indices.size();
        for (const auto& index : drawableFlag->mesh.indices) {
            gpu->index_buffers[this->index_buffer_index]->indices.push_back(index);
        }

        auto* transformComp = ecs::getComponentPtr<Transform3DComp>(scene, entity);
        auto* cameraComp = ecs::getComponentPtr<Camera3DComp>(scene, camera);
        auto* cameraTransformComp = ecs::getComponentPtr<Transform3DComp>(scene, camera);
        if (transformComp == nullptr || cameraComp == nullptr || cameraTransformComp == nullptr) {
            throw std::runtime_error("Render3DProcess: 实体或相机缺少 Transform3DComp / Camera3DComp");
        }
        auto modelMatrix = TransformSceneUtil::computeLocalToWorldMatrix(*transformComp, scene);
        auto cameraWorldMatrix = TransformSceneUtil::computeLocalToWorldMatrix(*cameraTransformComp, scene);
        auto viewMatrix = glm::inverse(cameraWorldMatrix);
        auto projectMatrix = Transform3DUtil::matProject(cameraComp->fov, cameraComp->a, cameraComp->nearZ, cameraComp->farZ);
        auto mvpMatrix = projectMatrix * viewMatrix * modelMatrix;

        const std::string pipelineName = resolveShaderPipelineName(drawableFlag->material, "3d_color");
        auto* uniform = new Uniform3D();
        uniform->mvpMatrix = mvpMatrix;
        uniform->modelMatrix = modelMatrix;
        uniform->viewMatrix = viewMatrix;
        uniform->cameraWorldPos = glm::vec3(cameraWorldMatrix[3]);
        const SoftRecipe* recipe = find3DRecipe(drawableFlag);
        uniform->texture = getCachedTexture(recipe != nullptr ? recipe->surface : nullptr);
        uniform->fragParams = resolveFragParams(drawableFlag->material, defaultSoftFragParams(pipelineName));

        gpu->uniform_buffers[this->uniform_buffer_index]->uniforms.push_back(uniform);
        renderContext->uniformOffsets[entity] = gpu->uniform_buffers[this->uniform_buffer_index]->uniforms.size() - 1;
    }
}

void Render3DProcess::draw(ecs::Scene* scene, ColorBuffer* target, Entity camera) {
    (void)camera;
    RenderPass render_pass{};
    render_pass.cur_target = target;
    render_pass.vert_buffer_offset = this->vert_buffer_index;
    render_pass.index_buffer_offset = this->index_buffer_index;
    render_pass.uniform_buffer_offset = this->uniform_buffer_index;
    render_pass.cur_shader = gpu->pipelines_mapping.at("3d_color");
    render_pass.edgeMode = false;
    render_pass.depthTest = true; // 3D 实体开启深度测试
    gpu->BeginRenderPass(render_pass);

    for (const auto entity : ecs::getEntities<Drawable3DFlag>(scene)) {
        auto* drawableFlag = ecs::getComponentPtr<Drawable3DFlag>(scene, entity);
        if (drawableFlag == nullptr || renderContext->uniformOffsets.count(entity) == 0) continue;

        const std::string pipelineName = resolveShaderPipelineName(drawableFlag->material, "3d_color");
        const auto it = gpu->pipelines_mapping.find(pipelineName);
        if (it == gpu->pipelines_mapping.end()) {
            throw std::runtime_error("软渲染 3D 未注册的 shader_pipeline 名称: " + pipelineName);
        }
        gpu->cur_render_pass.cur_shader = it->second;
        gpu->cur_render_pass.edgeMode = readWireframe3D(drawableFlag->material); // 默认实体填充，可显式开线框

        gpu->drawcall(renderContext->indexOffsets.at(entity), renderContext->indexCounts.at(entity),
                      renderContext->vertOffsets.at(entity), renderContext->uniformOffsets.at(entity));
    }
}

void Render3DProcess::endFrame() {
    gpu->vert_buffers[this->vert_buffer_index]->vertices.clear();
    gpu->index_buffers[this->index_buffer_index]->indices.clear();
    for (auto* uniform : gpu->uniform_buffers[this->uniform_buffer_index]->uniforms) {
        delete uniform;
    }
    gpu->uniform_buffers[this->uniform_buffer_index]->uniforms.clear();
}
