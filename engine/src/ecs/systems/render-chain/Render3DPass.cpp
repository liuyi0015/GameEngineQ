//
// Created by XL0002 on 2026/9/29.
//

#include "Render3DPass.h"

#include <array>
#include <cstring>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <vector>

#include "glm/ext/matrix_clip_space.hpp"
#include "glm/ext/matrix_transform.hpp"
#include "SDL3/SDL_gpu.h"

#include "MaterialShaderUtil.h"
#include "Render3DMath.h"
#include "SceneLights.h"
#include "ecs/BaseComponents.h"

static SDL_GPUGraphicsPipeline *create3DPipeline(SDL_GPUDevice *device, SDL_Window *window,
                                                 const char *vertPath, const char *fragPath,
                                                 Uint32 numFragUniforms, Uint32 numFragSamplers,
                                                 Uint32 vertexStride, int blendMode, bool depthWrite) {
    // blendMode：0 不透明；1 Alpha；2 Additive。粒子保持深度测试，但禁止写深度。
    SDL_GPUColorTargetBlendState blendState{};
    if (blendMode != 0) {
        blendState.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
        blendState.dst_color_blendfactor = blendMode == 1
            ? SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA : SDL_GPU_BLENDFACTOR_ONE;
        blendState.color_blend_op = SDL_GPU_BLENDOP_ADD;
        blendState.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        blendState.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        blendState.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        blendState.enable_blend = true;
    }
    SDL_GPUColorTargetDescription colorTargetDesc = {
        .format = SDL_GetGPUSwapchainTextureFormat(device, window),
        .blend_state = blendState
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
        .num_samplers = 0,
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
        .num_samplers = numFragSamplers,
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
    // 28B 顶点（ColorVertex3D）：loc0=pos3, loc1=color4
    // 48B 标准顶点（Vertex3D）：loc0=pos3, loc1=color4, loc2=normal3, loc3=uv2
    SDL_GPUVertexAttribute vertexAttributes7[] = {
        {.location = 0, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, .offset = 0},
        {.location = 1, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, .offset = sizeof(float) * 3}
    };
    SDL_GPUVertexAttribute vertexAttributes12[] = {
        {.location = 0, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, .offset = 0},
        {.location = 1, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, .offset = sizeof(float) * 3},
        {.location = 2, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, .offset = sizeof(float) * 7},
        {.location = 3, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, .offset = sizeof(float) * 10}
    };
    const bool isStandardLayout = (vertexStride == sizeof(float) * 12);

    SDL_GPUVertexBufferDescription vertexBufferDesc = {
        .slot = 0,
        .pitch = vertexStride,
        .input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX
    };
    SDL_GPUVertexInputState vertexInputState = {
        .vertex_buffer_descriptions = &vertexBufferDesc,
        .num_vertex_buffers = 1,
        .vertex_attributes = isStandardLayout ? vertexAttributes12 : vertexAttributes7,
        .num_vertex_attributes = isStandardLayout ? 4u : 2u
    };
    // 渲染管线创建（4）最终创建
    SDL_GPURasterizerState rasterizerState = {
        .fill_mode = SDL_GPU_FILLMODE_FILL,
        .cull_mode = SDL_GPU_CULLMODE_NONE
    };
    SDL_GPUGraphicsPipelineCreateInfo pipelineCreateInfo = {
        .vertex_shader = vertexShader,
        .fragment_shader = fragmentShader,
        .vertex_input_state = vertexInputState,
        .primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
        .rasterizer_state = rasterizerState,
        .depth_stencil_state = {
            .compare_op = SDL_GPU_COMPAREOP_GREATER,
            .enable_depth_test = true,
            .enable_depth_write = depthWrite
        },
        .target_info = targetInfo
    };
    SDL_GPUGraphicsPipeline* pipeline = SDL_CreateGPUGraphicsPipeline(device, &pipelineCreateInfo);
    if (pipeline == nullptr) {
        std::cerr << "渲染管线创建失败！" << SDL_GetError() << std::endl;
        SDL_ReleaseGPUShader(device, vertexShader);
        SDL_ReleaseGPUShader(device, fragmentShader);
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
    auto viewMatrix = glm::inverse(cameraWorldMatrix);
    // 主相机使用 Reverse-Z，近处映射为 1、远处映射为 0，配合 GREATER 与 clear_depth=0。
    auto projectMatrix = makeReverseZPerspective(cameraComp->fov, cameraComp->a, cameraComp->nearZ, cameraComp->farZ);
    MVP mvpMatrix={modelMatrix,viewMatrix,projectMatrix};
    return mvpMatrix;
}

namespace {
    uint64_t hashSurfacePixels(const SDL_Surface* surface) {
        if (surface == nullptr || surface->pixels == nullptr) return 0;
        uint64_t hash = 1469598103934665603ULL;
        auto mixByte = [&hash](uint8_t b) {
            hash ^= static_cast<uint64_t>(b);
            hash *= 1099511628211ULL;
        };
        const int meta[3] = {surface->w, surface->h, static_cast<int>(surface->format)};
        const auto* metaBytes = reinterpret_cast<const uint8_t*>(meta);
        for (size_t i = 0; i < sizeof(meta); ++i) mixByte(metaBytes[i]);
        const auto* pixels = static_cast<const uint8_t*>(surface->pixels);
        const size_t byteCount = static_cast<size_t>(surface->pitch) * static_cast<size_t>(surface->h);
        for (size_t i = 0; i < byteCount; ++i) mixByte(pixels[i]);
        return hash;
    }

    bool isEntityDrawableEnabled(ecs::Scene* scene, Entity entity) {
        const auto* enabled = ecs::getComponentPtr<ecs::Enabled>(scene, entity);
        return enabled == nullptr || enabled->value;
    }

    struct Pipeline3DSpec {
        const char* name;
        const char* vertPath;
        const char* fragPath;
        Uint32 numFragUniforms;
        Uint32 numFragSamplers;
        Uint32 vertexStride;               // 顶点字节步长：28（ColorVertex3D）或 48（Vertex3D）
        std::array<float, 16> defaultParams; // 3D 光照/材质参数块 4 个 vec4（64B）
        int blendMode = 0;                 // 0 不透明；1 Alpha；2 Additive
        bool depthWrite = true;
    };

    // 与 engine/assets/shader 编译产物对应；贴图采样器固定 set=2,binding=0，参数块固定 set=3,binding=0。
    const Pipeline3DSpec kPipeline3DSpecs[] = {
        {"3d_color",       "assets/shader/3d_color.vert.spv", "assets/shader/color.frag.spv",           0, 0, 28,
         {1, 1, 1, 1, 0.2f, 0.2f, 0.2f, 32.0f, 0, 5, 10, 0, 0, 0, 0, 0}},
        {"3d_lambert",     "assets/shader/3d_lit.vert.spv",   "assets/shader/3d_lambert.frag.spv",      1, 0, 28,
         {0.4f, 0.8f, 0.45f, 1.0f, 0.22f, 0.22f, 0.25f, 0, 0, 5, 10, 0, 0, 0, 0, 0}},
        {"3d_blinn_phong", "assets/shader/3d_lit.vert.spv",   "assets/shader/3d_blinn_phong.frag.spv",  1, 0, 28,
         {0.4f, 0.8f, 0.45f, 1.0f, 0.2f, 0.2f, 0.2f, 32.0f, 0, 5, 10, 0.5f, 0, 0, 0, 0}},
        {"3d_rim",         "assets/shader/3d_lit.vert.spv",   "assets/shader/3d_rim.frag.spv",          1, 0, 28,
         {0.4f, 0.8f, 0.45f, 0, 0.2f, 0.2f, 0.2f, 0, 0, 5, 10, 0, 0.3f, 0.8f, 1.0f, 3.0f}},
        {"3d_toon",        "assets/shader/3d_lit.vert.spv",   "assets/shader/3d_toon.frag.spv",         1, 0, 28,
         {0.4f, 0.8f, 0.45f, 0, 0.25f, 0.25f, 0.25f, 0, 0, 5, 10, 0, 0, 0, 0, 3.0f}},
        {"3d_fog",         "assets/shader/3d_lit.vert.spv",   "assets/shader/3d_fog.frag.spv",          1, 0, 28,
         {0.4f, 0.8f, 0.45f, 0, 0.22f, 0.22f, 0.22f, 0, 0.55f, 0.65f, 0.75f, 0, 20.0f, 80.0f, 0, 0}},
        {"3d_normal",      "assets/shader/3d_lit.vert.spv",   "assets/shader/3d_normal.frag.spv",       0, 0, 28,
         {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
        {"3d_depth",       "assets/shader/3d_lit.vert.spv",   "assets/shader/3d_depth.frag.spv",        1, 0, 28,
         {50.0f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
        // 3d_tex_* 系列：Vertex3D（48B）+ 平滑法线 + 1 个贴图采样器。
        // lambert/blinn_phong 有 2 个片元 uniform：slot 0 材质参数（p0=叠色，p1.w=shininess，p2.w=高光强度），slot 1 场景多光源块。
        {"3d_tex_lambert", "assets/shader/3d_tex.vert.spv",   "assets/shader/3d_tex_lambert.frag.spv",  2, 1, 48,
         {1, 1, 1, 1,   0, 0, 0, 0,     0, 0, 0, 0,      0, 0, 0, 0}},
        {"3d_tex_blinn_phong", "assets/shader/3d_tex.vert.spv", "assets/shader/3d_tex_blinn_phong.frag.spv", 2, 1, 48,
         {1, 1, 1, 1,   0, 0, 0, 32.0f, 0, 0, 0, 0.35f,  0, 0, 0, 0}},
        {"3d_tex_unlit",   "assets/shader/3d_tex.vert.spv",   "assets/shader/3d_tex_unlit.frag.spv",    1, 1, 48,
         {1.0f, 1.0f, 1.0f, 1.0f,     0, 0, 0, 0,                   0, 8, 24, 0,                   0, 0, 0, 0}},
        {"3d_particle_alpha", "assets/shader/3d_tex.vert.spv", "assets/shader/3d_particle.frag.spv",    1, 1, 48,
         {1.0f, 1.0f, 1.0f, 1.0f}, 1, false},
        {"3d_particle_additive", "assets/shader/3d_tex.vert.spv", "assets/shader/3d_particle.frag.spv", 1, 1, 48,
         {1.0f, 1.0f, 1.0f, 1.0f}, 2, false},
        // 带线性距离雾的多光源管线：p0=RGBA叠色，p2.rgb=雾色，p3.x/y=雾起止距离（surface 传 nullptr 自动用白图走顶点色）
        {"3d_tex_lambert_fog", "assets/shader/3d_tex.vert.spv", "assets/shader/3d_tex_lambert_fog.frag.spv", 2, 1, 48,
         {1, 1, 1, 1, 0, 0, 0, 0, 0.93f, 0.66f, 0.50f, 0, 65.0f, 185.0f, 0, 0}},
        {"3d_lambert_fog", "assets/shader/3d_lit.vert.spv",   "assets/shader/3d_lambert_fog.frag.spv",   2, 0, 28,
         {1, 1, 1, 1, 0, 0, 0, 0, 0.93f, 0.66f, 0.50f, 0, 65.0f, 185.0f, 0, 0}},
        // 水面：48B Vertex3D + 水深图（R=clamp(水深/encodeRange,0,1)）+ 材质参数与场景多光源。
        // Alpha 混合且禁止写深度（不透明地形/河床先写深度遮挡水上部分）；透明 pass 统一 model=单位阵，顶点须用世界坐标。
        // p0=浅水rgb+浅alpha，p1=深水rgb+深alpha，p2=雾色rgb+波纹强度，p3=雾起止/时间秒/水深满量程米。
        {"3d_water", "assets/shader/3d_tex.vert.spv", "assets/shader/3d_water.frag.spv", 2, 1, 48,
         {0.20f, 0.52f, 0.50f, 0.38f,  0.05f, 0.26f, 0.34f, 0.88f,
          0.64f, 0.78f, 0.89f, 1.0f,   2200.0f, 7800.0f, 0.0f, 6.0f},
         1, false},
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
    SDL_GPUSamplerCreateInfo samplerInfo = {
        .min_filter = SDL_GPU_FILTER_LINEAR,
        .mag_filter = SDL_GPU_FILTER_LINEAR,
        .mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST,
        .address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_REPEAT,
        .address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_REPEAT,
        .address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_REPEAT
    };
    sampler = SDL_CreateGPUSampler(device, &samplerInfo);

    whiteSurface = SDL_CreateSurface(1, 1, SDL_PIXELFORMAT_RGBA32);
    if (whiteSurface != nullptr) {
        SDL_FillSurfaceRect(whiteSurface, nullptr, SDL_MapSurfaceRGBA(whiteSurface, 255, 255, 255, 255));
    }
}

Render3DPass::~Render3DPass() {
    for (auto& [key, entry] : textures) {
        (void)key;
        if (entry.texture != nullptr) {
            SDL_ReleaseGPUTexture(device, entry.texture);
        }
    }
    textures.clear();
    if (whiteSurface != nullptr) {
        SDL_DestroySurface(whiteSurface);
        whiteSurface = nullptr;
    }
    if (sampler != nullptr) {
        SDL_ReleaseGPUSampler(device, sampler);
        sampler = nullptr;
    }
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
        device, window, spec->vertPath, spec->fragPath, spec->numFragUniforms,
        spec->numFragSamplers, spec->vertexStride, spec->blendMode, spec->depthWrite);
    if (pipe == nullptr) {
        throw std::runtime_error("3D 渲染管线创建失败: " + name);
    }
    pipelines.emplace(name, pipe);
    return pipe;
}

SDL_GPUTexture* Render3DPass::ensureTexture(SDL_Surface* surface, uint64_t revision) {
    if (surface == nullptr || surface->w <= 0 || surface->h <= 0 || surface->pixels == nullptr) {
        return nullptr;
    }
    TextureEntry& entry = textures[surface];
    uint64_t pixelHashToStore = 0;
    if (revision != 0) {
        // 显式版本号模式：不做每帧像素哈希，版本号与尺寸未变直接复用 GPU 纹理
        if (entry.texture != nullptr && entry.width == surface->w && entry.height == surface->h &&
            entry.usesExplicitRevision && entry.revision == revision) {
            return entry.texture;
        }
    } else {
        pixelHashToStore = hashSurfacePixels(surface);
        if (entry.texture != nullptr && entry.width == surface->w && entry.height == surface->h &&
            !entry.usesExplicitRevision && entry.pixelHash == pixelHashToStore) {
            return entry.texture;
        }
    }

    SDL_Surface* rgba = SDL_ConvertSurface(surface, SDL_PIXELFORMAT_RGBA32);
    if (rgba == nullptr) {
        std::cerr << "3D 贴图格式转换失败：" << SDL_GetError() << std::endl;
        return entry.texture;
    }

    const bool needNewTexture = (entry.texture == nullptr || entry.width != surface->w || entry.height != surface->h);
    SDL_GPUTexture* targetTexture = entry.texture;
    if (needNewTexture) {
        SDL_GPUTextureCreateInfo textureInfo = {
            .type = SDL_GPU_TEXTURETYPE_2D,
            .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
            .usage = SDL_GPU_TEXTUREUSAGE_SAMPLER,
            .width = static_cast<Uint32>(surface->w),
            .height = static_cast<Uint32>(surface->h),
            .layer_count_or_depth = 1,
            .num_levels = 1
        };
        targetTexture = SDL_CreateGPUTexture(device, &textureInfo);
        if (targetTexture == nullptr) {
            SDL_DestroySurface(rgba);
            return entry.texture;
        }
    }

    const size_t dataBytes = static_cast<size_t>(rgba->pitch) * static_cast<size_t>(rgba->h);
    SDL_GPUTransferBufferCreateInfo transferInfo = {
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
        .size = static_cast<Uint32>(dataBytes)
    };
    SDL_GPUTransferBuffer* transferBuffer = SDL_CreateGPUTransferBuffer(device, &transferInfo);
    SDL_GPUCommandBuffer* uploadCommandBuffer = nullptr;
    bool copied = false;
    if (transferBuffer != nullptr) {
        void* mapped = SDL_MapGPUTransferBuffer(device, transferBuffer, false);
        if (mapped != nullptr) {
            // 按 pitch 逐行复制到紧凑 RGBA 内存（SDL_CreateSurface 行字节数可能带对齐 padding）
            auto* dst = static_cast<uint8_t*>(mapped);
            const size_t rowBytes = static_cast<size_t>(surface->w) * 4;
            for (int y = 0; y < rgba->h; ++y) {
                std::memcpy(dst + static_cast<size_t>(y) * rowBytes,
                            static_cast<const uint8_t*>(rgba->pixels) + static_cast<size_t>(y) * rgba->pitch,
                            rowBytes);
            }
            SDL_UnmapGPUTransferBuffer(device, transferBuffer);
            uploadCommandBuffer = SDL_AcquireGPUCommandBuffer(device);
        }
    }
    if (uploadCommandBuffer != nullptr) {
        SDL_GPUCopyPass* copyPass = SDL_BeginGPUCopyPass(uploadCommandBuffer);
        SDL_GPUTextureTransferInfo source = {
            .transfer_buffer = transferBuffer,
            .offset = 0,
            .pixels_per_row = static_cast<Uint32>(surface->w),
            .rows_per_layer = static_cast<Uint32>(rgba->h)
        };
        SDL_GPUTextureRegion destination = {
            .texture = targetTexture,
            .w = static_cast<Uint32>(surface->w),
            .h = static_cast<Uint32>(surface->h),
            .d = 1
        };
        SDL_UploadToGPUTexture(copyPass, &source, &destination, false);
        SDL_EndGPUCopyPass(copyPass);
        copied = SDL_SubmitGPUCommandBuffer(uploadCommandBuffer);
    }
    if (transferBuffer != nullptr) {
        SDL_ReleaseGPUTransferBuffer(device, transferBuffer);
    }
    SDL_DestroySurface(rgba);

    if (copied) {
        if (needNewTexture && entry.texture != nullptr) {
            SDL_ReleaseGPUTexture(device, entry.texture); // SDL 内部延迟到 GPU 空闲后安全释放
        }
        entry.texture = targetTexture;
        entry.width = surface->w;
        entry.height = surface->h;
        entry.pixelHash = pixelHashToStore;
        entry.revision = revision;
        entry.usesExplicitRevision = (revision != 0);
    } else if (needNewTexture && targetTexture != nullptr) {
        SDL_ReleaseGPUTexture(device, targetTexture);
    }
    return entry.texture;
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
    if (scene == nullptr || sampler == nullptr ||
        !SDL_GetWindowSizeInPixels(window,&pixelWidth,&pixelHeight)||pixelWidth<=0||pixelHeight<=0||
        !ensureDepthTexture(static_cast<Uint32>(pixelWidth),static_cast<Uint32>(pixelHeight))) {
        return;
    }

    // 1) 收集当前场景贴图 surface（白图常驻兜底），清理不再被引用的 GPU 纹理缓存。
    std::unordered_set<SDL_Surface*> usedSurfaces;
    std::unordered_map<SDL_Surface*, uint64_t> surfaceRevisions;
    const auto all3d = ecs::getEntities<Drawable3DFlag>(scene);
    for (Entity entity : all3d) {
        const auto* drawable = ecs::getComponentPtr<Drawable3DFlag>(scene, entity);
        if (drawable == nullptr) continue;
        SDL_Surface* surface = resolveMaterialSurface(drawable->material);
        if (surface != nullptr) {
            usedSurfaces.insert(surface);
            const uint64_t rev = resolveMaterialTextureRevision(drawable->material);
            auto& slot = surfaceRevisions[surface];
            if (rev > slot) slot = rev; // 多材质共用同一 surface 时取最大版本号，保证任一显式更新都能触发重传
        }
    }
    usedSurfaces.insert(whiteSurface);

    for (auto it = textures.begin(); it != textures.end();) {
        if (!usedSurfaces.contains(it->first)) {
            if (it->second.texture != nullptr) {
                SDL_ReleaseGPUTexture(device, it->second.texture);
            }
            it = textures.erase(it);
        } else {
            ++it;
        }
    }
    // 2) 在 BeginGPURenderPass 之前完成贴图上传（GPU copy pass 不能嵌套在 render pass 内）。
    for (SDL_Surface* surface : usedSurfaces) {
        ensureTexture(surface, surfaceRevisions.contains(surface) ? surfaceRevisions[surface] : 0);
    }

    glm::vec4 clearColor(0.16f, 0.18f, 0.22f, 1.0f);
    if (const auto* cameraComp = ecs::getComponentPtr<Camera3DComp>(scene, camera)) {
        clearColor = cameraComp->clearColor;
    }

    // 定义颜色目标，渲染过程颜色目标 = “这次实际渲染要写到哪个纹理，怎么清空和保存”
    SDL_GPUColorTargetInfo colorTargetInfo = {
        .texture = targetTexture,
        .clear_color = { clearColor.r, clearColor.g, clearColor.b, clearColor.a },
        .load_op = SDL_GPU_LOADOP_CLEAR,
        .store_op = SDL_GPU_STOREOP_STORE
    };
    SDL_GPUDepthStencilTargetInfo depthTargetInfo = {
        .texture = depthTexture,
        .clear_depth = 0.0f,
        .load_op = SDL_GPU_LOADOP_CLEAR,
        .store_op = SDL_GPU_STOREOP_DONT_CARE,
        .stencil_load_op = SDL_GPU_LOADOP_DONT_CARE,
        .stencil_store_op = SDL_GPU_STOREOP_DONT_CARE
    };
    // 启动渲染过程，同时绑定深度目标，防止背面覆盖正面。
    // 每帧收集一次场景多光源：平行光优先 + 局部灯按离相机距离最近优先（最多 Config.h 的 kMaxSceneLights 盏，多余局部灯按距离裁剪不抛异常）。
    glm::vec3 camPos{0.0f};
    if (const auto* camTransform = ecs::getComponentPtr<Transform3DComp>(scene, camera)) {
        const glm::mat4 camWorld = TransformSceneUtil::computeLocalToWorldMatrix(*camTransform, scene);
        camPos = glm::vec3(camWorld[3]);
    }
    SceneLightsUniform lightsUniform = collectSceneLightsForCamera(scene, camPos);
    if (lightsUniform.cameraPosCount.w < 1.0f) {
        lightsUniform.lights[0] = makeFallbackDirectionalLight();
        lightsUniform.cameraPosCount.w = 1.0f;
    }

    SDL_GPURenderPass* renderPass = SDL_BeginGPURenderPass(commandBuffer, &colorTargetInfo, 1, &depthTargetInfo);
    SDL_GPUGraphicsPipeline* boundPipeline = nullptr;
    auto drawEntity = [&](Entity entity) {
        auto* drawable = ecs::getComponentPtr<Drawable3DFlag>(scene, entity);
        if (drawable == nullptr || !isEntityDrawableEnabled(scene, entity)) return;
        const auto meshIt = drawableMeshes.find(entity);
        if (meshIt == drawableMeshes.end() || meshIt->second.indexBuffer == nullptr ||
            meshIt->second.indexCount == 0) {
            return; // 尚未上传 GPU 网格的实体跳过，不用 at() 抛异常
        }

        const std::string pipelineName = resolveShaderPipelineName(drawable->material, "3d_color");
        const Pipeline3DSpec* spec = findPipeline3DSpec(pipelineName);
        if (spec == nullptr) throw std::runtime_error("未知的 3D shader_pipeline 名称: " + pipelineName);
        if (meshIt->second.vertexStride != spec->vertexStride) {
            std::ostringstream oss;
            oss << "3D 管线 " << pipelineName << " 要求顶点步长 " << spec->vertexStride
                << " 字节，但实体 " << entity << " 上传的顶点步长为 " << meshIt->second.vertexStride
                << " 字节（28B=ColorVertex3D，48B=Vertex3D）";
            throw std::runtime_error(oss.str());
        }

        SDL_GPUGraphicsPipeline* pipe = getOrCreatePipeline(pipelineName);
        if (pipe != boundPipeline) {
            SDL_BindGPUGraphicsPipeline(renderPass, pipe);
            boundPipeline = pipe;
        }

        SDL_GPUBufferBinding vboBinding = {
            .buffer = meshIt->second.vertexBuffer,
            .offset = meshIt->second.vertexOffset
        };
        SDL_BindGPUVertexBuffers(renderPass, 0, &vboBinding, 1);
        SDL_GPUBufferBinding iboBinding = {
            .buffer = meshIt->second.indexBuffer,
            .offset = meshIt->second.indexOffset,
        };
        SDL_BindGPUIndexBuffer(renderPass, &iboBinding, SDL_GPU_INDEXELEMENTSIZE_32BIT);

        MVP mvp = collectMVP(scene, entity, camera);
        // 粒子顶点已由 Particle3DSystem 生成为世界坐标，发射器 Transform 只决定新粒子的发射位置。
        if (spec->blendMode != 0) mvp.model = glm::mat4(1.0f);
        SDL_PushGPUVertexUniformData(commandBuffer, 0, &mvp, sizeof(MVP));
        if (spec->numFragUniforms > 0) {
            const std::array<float, 16> params = resolveFragParams(drawable->material, spec->defaultParams);
            SDL_PushGPUFragmentUniformData(commandBuffer, 0, params.data(), sizeof(params));
        }
        if (spec->numFragUniforms >= 2) {
            SDL_PushGPUFragmentUniformData(commandBuffer, 1, &lightsUniform, sizeof(lightsUniform));
        }
        if (spec->numFragSamplers > 0) {
            SDL_Surface* surface = resolveMaterialSurface(drawable->material);
            if (surface == nullptr) surface = whiteSurface;
            const auto texIt = textures.find(surface);
            if (texIt != textures.end() && texIt->second.texture != nullptr) {
                SDL_GPUTextureSamplerBinding textureBinding = {
                    .texture = texIt->second.texture,
                    .sampler = sampler
                };
                SDL_BindGPUFragmentSamplers(renderPass, 0, &textureBinding, 1);
            }
        }
        SDL_DrawGPUIndexedPrimitives(renderPass, static_cast<Uint32>(meshIt->second.indexCount), 1, 0, 0, 0);
    };

    std::vector<Entity> transparentEntities;
    for (const Entity entity : all3d) {
        const auto* drawable = ecs::getComponentPtr<Drawable3DFlag>(scene, entity);
        if (drawable == nullptr) continue;
        const Pipeline3DSpec* spec = findPipeline3DSpec(resolveShaderPipelineName(drawable->material, "3d_color"));
        if (spec != nullptr && spec->blendMode != 0) transparentEntities.push_back(entity);
        else drawEntity(entity); // 所有现有不透明物体保持先画
    }
    const auto viewDepth = [&](Entity entity) {
        const auto* transform = ecs::getComponentPtr<Transform3DComp>(scene, entity);
        if (transform == nullptr) return 0.0f;
        const glm::mat4 world = TransformSceneUtil::computeLocalToWorldMatrix(*transform, scene);
        const glm::vec3 delta = glm::vec3(world[3]) - camPos;
        return glm::dot(delta, delta);
    };
    std::sort(transparentEntities.begin(), transparentEntities.end(), [&](Entity a, Entity b) {
        return viewDepth(a) > viewDepth(b);
    });
    for (const Entity entity : transparentEntities) drawEntity(entity);
    SDL_EndGPURenderPass(renderPass);

}
