//
// Created by XL0002 on 2026/9/29.
//

#include "Render3DPass.h"

#include <array>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
#include <any>

#include "glm/ext/matrix_clip_space.hpp"
#include "glm/ext/matrix_transform.hpp"
#include "SDL3/SDL_gpu.h"

#include "MaterialShaderUtil.h"

static SDL_GPUGraphicsPipeline *create3DPipeline(SDL_GPUDevice *device, SDL_Window *window,
                                                 const char *vertPath, const char *fragPath,
                                                 Uint32 numFragUniforms) {
    // 渲染管线创建（1）输出目标格式定义，这里就是接受颜色
    SDL_GPUColorTargetDescription colorTargetDesc = {
        .format = SDL_GetGPUSwapchainTextureFormat(device, window),
        .blend_state = SDL_GPU_BLENDFACTOR_INVALID// 后续可以在这里启用混合
    };
    // ----目标信息创建
    SDL_GPUGraphicsPipelineTargetInfo targetInfo = {
        .color_target_descriptions = &colorTargetDesc,
        .num_color_targets = 1,
        .depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT,
        .has_depth_stencil_target = true
    };
    // 渲染管线创建（2）着色器
    // ----顶点着色器
    size_t vsCodeSize = 0;
    void* vsCode = SDL_LoadFile(vertPath, &vsCodeSize);
    if (vsCode == nullptr) {
        std::cerr << "顶点着色器文件加载失败: " << vertPath << " " << SDL_GetError() << std::endl;
        return nullptr;
    }
    SDL_GPUShaderCreateInfo vsCreateInfo = {
        .code_size = vsCodeSize,
        .code = (Uint8*)vsCode,
        .entrypoint = "main",
        .format = SDL_GetGPUShaderFormats(device),
        .stage = SDL_GPU_SHADERSTAGE_VERTEX,//这里真正告诉GPU这是顶点着色器
        .num_uniform_buffers = 1
    };
    SDL_GPUShader* vertexShader = SDL_CreateGPUShader(device, &vsCreateInfo);
    SDL_free(vsCode);
    if (vertexShader == nullptr) {
        std::cerr << "顶点着色器创建失败: " << vertPath << " " << SDL_GetError() << std::endl;
        return nullptr;
    }
    // ----片元着色器
    size_t fsCodeSize = 0;
    void* fsCode = SDL_LoadFile(fragPath, &fsCodeSize);
    if (fsCode == nullptr) {
        std::cerr << "片元着色器文件加载失败: " << fragPath << " " << SDL_GetError() << std::endl;
        SDL_ReleaseGPUShader(device, vertexShader);
        return nullptr;
    }
    SDL_GPUShaderCreateInfo fsCreateInfo = {
        .code_size = fsCodeSize,
        .code = (Uint8*)fsCode,
        .entrypoint = "main",
        .format = SDL_GetGPUShaderFormats(device),
        .stage = SDL_GPU_SHADERSTAGE_FRAGMENT,
        .num_uniform_buffers = numFragUniforms
    };
    SDL_GPUShader* fragmentShader = SDL_CreateGPUShader(device, &fsCreateInfo);
    SDL_free(fsCode);
    if (fragmentShader == nullptr) {
        std::cerr << "片元着色器创建失败: " << fragPath << " " << SDL_GetError() << std::endl;
        SDL_ReleaseGPUShader(device, vertexShader);
        return nullptr;
    }

    // （3）输入信息格式定义
    // ----顶点属性信息
    // --------0号位: 位置XY
    SDL_GPUVertexAttribute vertexAttributes[]{
        //pos
        {
            .location = 0,
            .buffer_slot=0,
            .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3,
            .offset = 0,
        },
        //color(4)
        {
            .location = 1,
            .buffer_slot=0,
            .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4,
            .offset =  sizeof(float)*3
        }
    };

    // ----顶点缓冲区描述
    SDL_GPUVertexBufferDescription vertexBufferDesc = {
        .slot =0,//定义缓冲区编号
        .pitch =  sizeof(float) * 7,
        .input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX
    };
    // ----总格式
    SDL_GPUVertexInputState vertexInputState = {
        .vertex_buffer_descriptions = &vertexBufferDesc,
        .num_vertex_buffers = 1,
        .vertex_attributes = vertexAttributes,
        .num_vertex_attributes = 2,
    };
    // 渲染管线创建（4）最终创建
    SDL_GPUGraphicsPipelineCreateInfo pipelineCreateInfo = {
        .vertex_shader = vertexShader,
        .fragment_shader = fragmentShader,
        .vertex_input_state = vertexInputState,
        .primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
        .depth_stencil_state = {
            .compare_op = SDL_GPU_COMPAREOP_LESS,
            .enable_depth_test = true,
            .enable_depth_write = true
        },
        .target_info = targetInfo
    };
    SDL_GPUGraphicsPipeline* pipeline = SDL_CreateGPUGraphicsPipeline(device, &pipelineCreateInfo);
    if (pipeline == nullptr) {
        std::cerr << "渲染管线创建失败！" << std::endl;
        return nullptr;
    }
    SDL_ReleaseGPUShader(device, vertexShader);
    SDL_ReleaseGPUShader(device, fragmentShader);
    return pipeline;
}

#include "../../util/TransformSceneUtil.h"
#include "../../Util.h"
#include "../../../ecs/comps/RenderComponents.h"

static MVP collectMVP(ecs::Scene* scene,Entity entity,Entity camera) {
    auto drawableFlag= ecs::getComponentPtr<Drawable3DFlag>(scene, entity);
    auto transformComp = ecs::getComponentPtr<Transform3DComp>(scene, entity);
    auto cameraComp = ecs::getComponentPtr<Camera3DComp>(scene, camera);
    auto cameraTransformComp=ecs::getComponentPtr<Transform3DComp>(scene, camera);
    assert(transformComp!=nullptr&&drawableFlag!=nullptr&&cameraComp!=nullptr&&cameraTransformComp!=nullptr);
    auto modelMatrix=TransformSceneUtil::computeLocalToWorldMatrix(*transformComp,scene);
    auto cameraWorldMatrix = TransformSceneUtil::computeLocalToWorldMatrix(*cameraTransformComp, scene);
    // Transform3D debugTransform=Transform3DUtil::matrixToTransform(modelMatrix);
    // transformComp->transform.print();
    // debugTransform.print();
    auto viewMatrix = glm::inverse(cameraWorldMatrix);
    // auto projectMatrix=Transform3DUtil::matProject(cameraComp->fov,cameraComp->a,cameraComp->nearZ,cameraComp->farZ);
    // auto viewMatrix=glm::lookAt(cameraTransformComp->transform.position, glm::vec3(1,1,-1)*cameraTransformComp->transform.rotation, glm::vec3(0.0f, 1.0f, 0.0f)*cameraTransformComp->transform.rotation);
    // SDL GPU 使用 [0, 1] 深度范围，不能使用 GLM 默认的 [-1, 1] 投影。
    auto projectMatrix=glm::perspectiveRH_ZO(glm::radians(cameraComp->fov), cameraComp->a, cameraComp->nearZ, cameraComp->farZ);
    MVP mvpMatrix={modelMatrix,viewMatrix,projectMatrix};
    glm::vec4 debugPos={10,10,100,1};
    glm::vec4 debugndc=projectMatrix*viewMatrix*modelMatrix*debugPos;
    // std::cout<<debugndc.x<<","<<debugndc.y<<","<<debugndc.z<<","<<debugndc.w<<std::endl;
    return mvpMatrix;
}
namespace {
    struct Pipeline3DSpec {
        const char* name;
        const char* vertPath;
        const char* fragPath;
        Uint32 numFragUniforms;
        std::array<float, 16> defaultParams; // 3D 光照参数块 4 个 vec4（64B）
    };

    // 顶点均为现有 7-float 布局（pos3 + color4）+ MVP(set=1,binding=0)，参数含义见对应 .frag.glsl 头部注释。
    const Pipeline3DSpec kPipeline3DSpecs[] = {
        {"3d_color",       "assets/shader/3d_color.vert.spv", "assets/shader/color.frag.spv",           0,
         {1, 1, 1, 1, 0.2f, 0.2f, 0.2f, 32.0f, 0, 5, 10, 0, 0, 0, 0, 0}},
        {"3d_lambert",     "assets/shader/3d_lit.vert.spv",   "assets/shader/3d_lambert.frag.spv",      1,
         {0.4f, 0.8f, 0.45f, 1.0f, 0.22f, 0.22f, 0.25f, 0, 0, 5, 10, 0, 0, 0, 0, 0}},
        {"3d_blinn_phong", "assets/shader/3d_lit.vert.spv",   "assets/shader/3d_blinn_phong.frag.spv",  1,
         {0.4f, 0.8f, 0.45f, 1.0f, 0.2f, 0.2f, 0.2f, 32.0f, 0, 5, 10, 0.5f, 0, 0, 0, 0}},
        {"3d_rim",         "assets/shader/3d_lit.vert.spv",   "assets/shader/3d_rim.frag.spv",          1,
         {0.4f, 0.8f, 0.45f, 0, 0.2f, 0.2f, 0.2f, 0, 0, 5, 10, 0, 0.3f, 0.8f, 1.0f, 3.0f}},
        {"3d_toon",        "assets/shader/3d_lit.vert.spv",   "assets/shader/3d_toon.frag.spv",         1,
         {0.4f, 0.8f, 0.45f, 0, 0.25f, 0.25f, 0.25f, 0, 0, 5, 10, 0, 0, 0, 0, 3.0f}},
        {"3d_fog",         "assets/shader/3d_lit.vert.spv",   "assets/shader/3d_fog.frag.spv",          1,
         {0.4f, 0.8f, 0.45f, 0, 0.22f, 0.22f, 0.22f, 0, 0.55f, 0.65f, 0.75f, 0, 20.0f, 80.0f, 0, 0}},
        {"3d_normal",      "assets/shader/3d_lit.vert.spv",   "assets/shader/3d_normal.frag.spv",       0,
         {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
        {"3d_depth",       "assets/shader/3d_lit.vert.spv",   "assets/shader/3d_depth.frag.spv",        1,
         {50.0f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    };

    const Pipeline3DSpec* findPipeline3DSpec(const std::string& name) {
        for (const auto& spec : kPipeline3DSpecs) {
            if (name == spec.name) return &spec;
        }
        return nullptr;
    }
}

Render3DPass::Render3DPass(SDL_GPUDevice *device, SDL_Window *window):device(device),window(window) {
    pipelines["3d_color"] = getOrCreatePipeline("3d_color");
}

Render3DPass::~Render3DPass() {
    for (auto& [name, pipe] : pipelines) {
        (void)name;
        if (pipe != nullptr) {
            SDL_ReleaseGPUGraphicsPipeline(device, pipe);
        }
    }
    pipelines.clear();
    if (depthTexture!=nullptr) {
        SDL_ReleaseGPUTexture(device,depthTexture);
        depthTexture = nullptr;
    }
}

SDL_GPUGraphicsPipeline* Render3DPass::getOrCreatePipeline(const std::string& name) {
    if (const auto it = pipelines.find(name); it != pipelines.end()) {
        return it->second;
    }
    const Pipeline3DSpec* spec = findPipeline3DSpec(name);
    if (spec == nullptr) {
        throw std::runtime_error("未知的 3D shader_pipeline 名称: " + name);
    }
    SDL_GPUGraphicsPipeline* pipe = create3DPipeline(
        device, window, spec->vertPath, spec->fragPath, spec->numFragUniforms);
    if (pipe == nullptr) {
        throw std::runtime_error("3D 渲染管线创建失败: " + name);
    }
    pipelines.emplace(name, pipe);
    return pipe;
}

bool Render3DPass::ensureDepthTexture(Uint32 width,Uint32 height) {
    if (depthTexture!=nullptr&&depthTextureWidth==width&&depthTextureHeight==height) {
        return true;
    }
    SDL_GPUTextureCreateInfo createInfo = {
        .type = SDL_GPU_TEXTURETYPE_2D,
        .format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT,
        .usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET,
        .width = width,
        .height = height,
        .layer_count_or_depth = 1,
        .num_levels = 1
    };
    auto* newDepthTexture=SDL_CreateGPUTexture(device,&createInfo);
    if (newDepthTexture==nullptr) {
        std::cerr<<"深度纹理创建失败："<<SDL_GetError()<<std::endl;
        return false;
    }
    if (depthTexture!=nullptr) {
        SDL_ReleaseGPUTexture(device,depthTexture);
    }
    depthTexture=newDepthTexture;
    depthTextureWidth=width;
    depthTextureHeight=height;
    return true;
}

void Render3DPass::draw(ecs::Scene *scene,SDL_GPUTexture* targetTexture,SDL_GPUCommandBuffer* commandBuffer,
    const std::unordered_map<Entity,DrawableGPUMesh>& drawableMeshes,Entity camera) {

    int pixelWidth=0,pixelHeight=0;
    if (!SDL_GetWindowSizeInPixels(window,&pixelWidth,&pixelHeight)||pixelWidth<=0||pixelHeight<=0||
        !ensureDepthTexture(static_cast<Uint32>(pixelWidth),static_cast<Uint32>(pixelHeight))) {
        return;
    }

    // 定义颜色目标，渲染过程颜色目标 = “这次实际渲染要写到哪个纹理，怎么清空和保存”
    SDL_GPUColorTargetInfo colorTargetInfo = {
        .texture = targetTexture,
        .clear_color = { 0.0f, 0.0f, 0.0f, 1.0f },
        .load_op = SDL_GPU_LOADOP_CLEAR,
        .store_op = SDL_GPU_STOREOP_STORE
    };
    SDL_GPUDepthStencilTargetInfo depthTargetInfo = {
        .texture = depthTexture,
        .clear_depth = 1.0f,
        .load_op = SDL_GPU_LOADOP_CLEAR,
        .store_op = SDL_GPU_STOREOP_DONT_CARE,
        .stencil_load_op = SDL_GPU_LOADOP_DONT_CARE,
        .stencil_store_op = SDL_GPU_STOREOP_DONT_CARE
    };
    // 启动渲染过程，同时绑定深度目标，防止背面覆盖正面。
    SDL_GPURenderPass* renderPass = SDL_BeginGPURenderPass(commandBuffer, &colorTargetInfo, 1, &depthTargetInfo);
    SDL_GPUGraphicsPipeline* boundPipeline = nullptr;
    for (auto entity:ecs::getEntities<Drawable3DFlag>(scene)) {
        auto* drawable = ecs::getComponentPtr<Drawable3DFlag>(scene, entity);
        if (drawable == nullptr) continue;
        const std::string pipelineName = resolveShaderPipelineName(drawable->material, "3d_color");
        // 绑定渲染管线（同一管线连续绘制时不重复 Bind）
        SDL_GPUGraphicsPipeline* pipe = getOrCreatePipeline(pipelineName);
        if (pipe != boundPipeline) {
            SDL_BindGPUGraphicsPipeline(renderPass, pipe);
            boundPipeline = pipe;
        }

        // 绑定顶点缓冲区
        SDL_GPUBufferBinding vboBinding = {
            .buffer = drawableMeshes.at(entity).vertexBuffer,
            .offset = drawableMeshes.at(entity).vertexOffset
        };
        SDL_BindGPUVertexBuffers(renderPass, 0, &vboBinding, 1);
        //绑定索引缓冲区
        SDL_GPUBufferBinding iboBinding = {
            .buffer = drawableMeshes.at(entity).indexBuffer,
            .offset = drawableMeshes.at(entity).indexOffset,
        };
        SDL_BindGPUIndexBuffer(renderPass, &iboBinding, SDL_GPU_INDEXELEMENTSIZE_32BIT);
        //视口
        // SDL_GPUViewport viewport = {
        //     .w=500,
        //     .h=500,
        // };
        // SDL_SetGPUViewport(renderPass,&viewport);

        MVP mvp=collectMVP(scene,entity,camera);//todo 临时变量会不会提交前被销毁？
        SDL_PushGPUVertexUniformData(commandBuffer, 0, &mvp, sizeof(MVP));
        if (const Pipeline3DSpec* spec = findPipeline3DSpec(pipelineName);
            spec != nullptr && spec->numFragUniforms > 0) {
            const std::array<float, 16> params = resolveFragParams(drawable->material, spec->defaultParams);
            SDL_PushGPUFragmentUniformData(commandBuffer, 0, params.data(), sizeof(params));
        }
        // 三角形绘制: 绘制图元，一个索引结构体对应3个数字
        SDL_DrawGPUIndexedPrimitives(renderPass,drawableMeshes.at(entity).indexCount, 1, 0, 0, 0);
    }
    // 结束渲染过程
    SDL_EndGPURenderPass(renderPass);

}
