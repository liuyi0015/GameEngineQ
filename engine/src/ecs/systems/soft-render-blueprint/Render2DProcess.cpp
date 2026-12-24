//
// Created by XL0002 on 2026/7/22.
//

#include "Render2DProcess.h"

#include <algorithm>
#include <cassert>
#include <stdexcept>

#include "Shaders.h"
#include "RenderComponents.h"
#include "../../../core/ResourceManager.hpp"
#include "../../../ecs/Util.h"
#include "../../../renderer/soft-render/GpuSimulator.h"
#include "../../../transform/transform2d/Transform2D.h"
#include "../../util/TransformSceneUtil.h"
#include "../../../transform/transform2d/Transform2DUtil.h"
#include "../../../ecs/comps/RenderComponents.h"

void Render2DProcess::initBuffers() {
    gpu->vert_buffers.push_back(new VertexBuffer());
    vert_buffer_index=gpu->vert_buffers.size()-1;
    gpu->index_buffers.push_back(new IndiceBuffer());
    index_buffer_index=gpu->index_buffers.size()-1;
    gpu->uniform_buffers.push_back(new UniformBuffer());
    uniform_buffer_index=gpu->uniform_buffers.size()-1;
}

void Render2DProcess::registerPipelines() {

    //就用默认的
    auto pipeline=new Default2DShader();
    gpu->pipelines_mapping["2d_pipeline"]=pipeline;
}

//渲染蓝图里唯一依赖transform的函数，但是又不好提出去，怪怪的
static Uniform * collectUniform(ecs::Scene* scene,Entity entity,Entity camera) {
    auto drawableFlag= ecs::getComponentPtr<Drawable2DFlag>(scene, entity);
    auto transformComp = ecs::getComponentPtr<Transform2DComp>(scene, entity);
    auto cameraComp = ecs::getComponentPtr<Camera2DComp>(scene, camera);
    auto cameraTransformComp=ecs::getComponentPtr<Transform2DComp>(scene, camera);
    assert(transformComp!=nullptr&&drawableFlag!=nullptr&&cameraComp!=nullptr&&cameraTransformComp!=nullptr);
    auto cameraWorldTransform=TransformSceneUtil::computeLocalToWorldTransform(*cameraTransformComp,scene);
    auto worldTransform = TransformSceneUtil::computeLocalToWorldTransform(*transformComp,scene);
    auto modelMatrix=Transform2DUtil::transformToMatrix(worldTransform);
    auto viewMatrix = Transform2DUtil::getReverseTransformToMatrix(cameraWorldTransform);
    int clipW=cameraComp->captureWidth;
    int clipH=cameraComp->captureHeight;
    auto projectMatrix=glm::mat3(
        2.0f/clipW,0,0,
        0,2.0f/clipH,0,
        0,0,1
        );//没有投影但要坐标归一化
    //列向量约定
    auto mvpMatrix=projectMatrix*viewMatrix*modelMatrix;
    constexpr const char* recipeKey = "2dprocess";
    auto recipeIt = drawableFlag->material.passRecipeMap.find(recipeKey);
    if (recipeIt == drawableFlag->material.passRecipeMap.end()) {
        throw std::runtime_error("Drawable2DFlag 缺少 2dprocess 的 SoftRecipe");
    }
    auto* recipe = std::any_cast<SoftRecipe>(&recipeIt->second);
    if (recipe == nullptr) {
        throw std::runtime_error("2dprocess 的材质配置不是 SoftRecipe");
    }
    SDL_Surface* texture=recipe->surface;
    auto* uniform=new Uniform2D();
    uniform->mvpMatrix=mvpMatrix;
    if (texture!=nullptr) {
        uniform->texture=new ColorBuffer(texture);
    }
    // uniform.color=drawableFlag.value().color;
    return uniform;
}
void Render2DProcess::uploadData(ecs::Scene* scene) {
    if (ecs::searchEntity<Camera2DComp>(scene).empty())return;
    Entity camera=ecs::searchEntity<Camera2DComp>(scene)[0];

    for (const auto entity:ecs::getEntities<Drawable2DFlag>(scene)) {
        auto* drawableFlag= ecs::getComponentPtr<Drawable2DFlag>(scene, entity);
        //上传顶点
        renderContext->vertOffsets[entity]=gpu->vert_buffers[this->vert_buffer_index]->vertices.size();
        renderContext->vertCounts[entity]=drawableFlag->mesh.vertices.size();
        for (const auto & vertice : drawableFlag->mesh.vertices) {
            gpu->vert_buffers[this->vert_buffer_index]->vertices.push_back(vertice);
        }
        //上传索引
        renderContext->indexOffsets[entity]=gpu->index_buffers[this->index_buffer_index]->indices.size();
        renderContext->indexCounts[entity]=drawableFlag->mesh.indices.size();
        for (const auto & index : drawableFlag->mesh.indices) {
            gpu->index_buffers[this->index_buffer_index]->indices.push_back(index);
        }
        Uniform* uniform=collectUniform(scene,entity,camera);
        gpu->uniform_buffers[this->uniform_buffer_index]->uniforms.push_back(uniform);
        renderContext->uniformOffsets[entity]=gpu->uniform_buffers[this->uniform_buffer_index]->uniforms.size()-1;
    }
}

void Render2DProcess::draw(ecs::Scene* scene,ColorBuffer* target,Entity camera) {
    //按pipeline分组排序
    //或者说先整体排序再分组
    std::vector<std::pair<int,Entity>> drawableEntities;
    for (const auto entity:ecs::getEntities<Drawable2DFlag>(scene)) {
        auto* drawableFlag = ecs::getComponentPtr<Drawable2DFlag>(scene, entity);
        if (drawableFlag!=nullptr) {
            drawableEntities.push_back({drawableFlag->z_order,entity});
        }
    }
    // sort by zOrder (ascending), stable to preserve insertion order for equal z
    std::stable_sort(drawableEntities.begin(), drawableEntities.end(),
                     [](const auto &a, const auto &b){ return a.first < b.first; });
    //绑定渲染目标
    RenderPass render_pass;
    render_pass.cur_target=target;
    render_pass.vert_buffer_offset=this->vert_buffer_index;
    render_pass.index_buffer_offset=this->index_buffer_index;
    render_pass.uniform_buffer_offset=this->uniform_buffer_index;
    //绑定渲染管线 todo 未分组
    render_pass.cur_shader=gpu->pipelines_mapping["2d_pipeline"];

    gpu->BeginRenderPass(render_pass);
    //顶点分组
    for (int i=0;i<drawableEntities.size();i++) {
        Entity entity=drawableEntities[i].second;
        auto indexOffset=renderContext->indexOffsets[entity];
        auto indexCount=renderContext->indexCounts[entity];
        auto vertOffset=renderContext->vertOffsets[entity];
        auto uniformOffset=renderContext->uniformOffsets[entity];
        gpu->drawcall(indexOffset,indexCount,vertOffset,uniformOffset);
    }
}

void Render2DProcess::endFrame() {

    //清理
    gpu->vert_buffers[this->vert_buffer_index]->vertices.clear();
    gpu->index_buffers[this->index_buffer_index]->indices.clear();
    for (auto* uniform:gpu->uniform_buffers[this->uniform_buffer_index]->uniforms) {
        delete uniform;
    }
    gpu->uniform_buffers[this->uniform_buffer_index]->uniforms.clear();
}

