#include "Render2DPass.h"
#include "../../../Config.h"

#include <algorithm>
#include <any>
#include <array>
#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include <glm/mat3x3.hpp>
#include <glm/mat4x4.hpp>

#include "glm/vec2.hpp"
#include "../../Util.h"
#include "../../BaseComponents.h"
#include "../../comps/RenderComponents.h"
#include "MaterialShaderUtil.h"
#include "../../util/TransformSceneUtil.h"
#include "../../../transform/transform2d/Transform2DUtil.h"

namespace {
    struct GpuVertex2D {
        float x, y;
        float u, v;
    };

    SDL_GPUShader* loadShader(SDL_GPUDevice* device, const char* path, SDL_GPUShaderStage stage,
                              Uint32 numUniformBuffers, Uint32 numSamplers) {
        size_t codeSize = 0;
        void* code = SDL_LoadFile(path, &codeSize);
        if (code == nullptr) {
            std::cerr << "2D 着色器加载失败 " << path << "：" << SDL_GetError() << std::endl;
            return nullptr;
        }
        SDL_GPUShaderCreateInfo createInfo = {
            .code_size = codeSize,
            .code = static_cast<Uint8*>(code),
            .entrypoint = "main",
            .format = SDL_GetGPUShaderFormats(device),
            .stage = stage,
            .num_samplers = numSamplers,
            .num_uniform_buffers = numUniformBuffers
        };
        SDL_GPUShader* shader = SDL_CreateGPUShader(device, &createInfo);
        SDL_free(code);
        if (shader == nullptr) {
            std::cerr << "2D 着色器创建失败 " << path << "：" << SDL_GetError() << std::endl;
        }
        return shader;
    }

    SDL_GPUGraphicsPipeline* createPipeline(SDL_GPUDevice* device, SDL_Window* window,
                                            const char* vertFile, const char* fragFile, Uint32 numFragUniforms) {
        SDL_GPUShader* vertexShader = loadShader(
            device, vertFile, SDL_GPU_SHADERSTAGE_VERTEX, 1, 0);
        SDL_GPUShader* fragmentShader = loadShader(
            device, fragFile, SDL_GPU_SHADERSTAGE_FRAGMENT, numFragUniforms, 1);
        if (vertexShader == nullptr || fragmentShader == nullptr) {
            if (vertexShader != nullptr) SDL_ReleaseGPUShader(device, vertexShader);
            if (fragmentShader != nullptr) SDL_ReleaseGPUShader(device, fragmentShader);
            return nullptr;
        }

        SDL_GPUVertexAttribute attributes[] = {
            {.location = 0, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, .offset = 0},
            {.location = 1, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, .offset = sizeof(float) * 2}
        };
        SDL_GPUVertexBufferDescription bufferDescription = {
            .slot = 0,
            .pitch = sizeof(float) * 4,
            .input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX
        };
        SDL_GPUVertexInputState inputState = {
            .vertex_buffer_descriptions = &bufferDescription,
            .num_vertex_buffers = 1,
            .vertex_attributes = attributes,
            .num_vertex_attributes = 2
        };

        SDL_GPUColorTargetBlendState blendState = {
            .src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA,
            .dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
            .color_blend_op = SDL_GPU_BLENDOP_ADD,
            .src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE,
            .dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
            .alpha_blend_op = SDL_GPU_BLENDOP_ADD,
            .enable_blend = true
        };
        SDL_GPUColorTargetDescription colorTarget = {
            .format = SDL_GetGPUSwapchainTextureFormat(device, window),
            .blend_state = blendState
        };
        SDL_GPUGraphicsPipelineTargetInfo targetInfo = {
            .color_target_descriptions = &colorTarget,
            .num_color_targets = 1,
            .has_depth_stencil_target = false
        };
        SDL_GPURasterizerState rasterizerState = {
            .fill_mode = SDL_GPU_FILLMODE_FILL,
            .cull_mode = SDL_GPU_CULLMODE_NONE
        };

        SDL_GPUGraphicsPipelineCreateInfo createInfo{};
        createInfo.vertex_shader = vertexShader;
        createInfo.fragment_shader = fragmentShader;
        createInfo.vertex_input_state = inputState;
        createInfo.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        createInfo.rasterizer_state = rasterizerState;
        createInfo.target_info = targetInfo;

        SDL_GPUGraphicsPipeline* pipeline = SDL_CreateGPUGraphicsPipeline(device, &createInfo);
        SDL_ReleaseGPUShader(device, vertexShader);
        SDL_ReleaseGPUShader(device, fragmentShader);
        if (pipeline == nullptr) {
            std::cerr << "2D 渲染管线创建失败：" << SDL_GetError() << std::endl;
        }
        return pipeline;
    }

    bool uploadToBuffer(SDL_GPUDevice* device, SDL_GPUBuffer* buffer, const void* data, size_t dataBytes) {
        if (buffer == nullptr || data == nullptr || dataBytes == 0) {
            return false;
        }
        SDL_GPUTransferBufferCreateInfo transferInfo = {
            .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
            .size = static_cast<Uint32>(dataBytes)
        };
        SDL_GPUTransferBuffer* transferBuffer = SDL_CreateGPUTransferBuffer(device, &transferInfo);
        if (transferBuffer == nullptr) {
            return false;
        }
        void* transferData = SDL_MapGPUTransferBuffer(device, transferBuffer, false);
        if (transferData == nullptr) {
            SDL_ReleaseGPUTransferBuffer(device, transferBuffer);
            return false;
        }
        std::memcpy(transferData, data, dataBytes);
        SDL_UnmapGPUTransferBuffer(device, transferBuffer);

        SDL_GPUCommandBuffer* commandBuffer = SDL_AcquireGPUCommandBuffer(device);
        if (commandBuffer == nullptr) {
            SDL_ReleaseGPUTransferBuffer(device, transferBuffer);
            return false;
        }
        SDL_GPUCopyPass* copyPass = SDL_BeginGPUCopyPass(commandBuffer);
        SDL_GPUTransferBufferLocation source = {.transfer_buffer = transferBuffer, .offset = 0};
        SDL_GPUBufferRegion destination = {
            .buffer = buffer, .offset = 0, .size = static_cast<Uint32>(dataBytes)
        };
        SDL_UploadToGPUBuffer(copyPass, &source, &destination, false);
        SDL_EndGPUCopyPass(copyPass);
        const bool submitted = SDL_SubmitGPUCommandBuffer(commandBuffer);
        SDL_ReleaseGPUTransferBuffer(device, transferBuffer);
        return submitted;
    }

    SDL_GPUBuffer* createAndUploadBuffer(SDL_GPUDevice* device, SDL_GPUBufferUsageFlags usage,
                                         const void* data, size_t dataBytes) {
        SDL_GPUBufferCreateInfo createInfo = {
            .usage = usage, .size = static_cast<Uint32>(dataBytes)
        };
        SDL_GPUBuffer* buffer = SDL_CreateGPUBuffer(device, &createInfo);
        if (buffer != nullptr && !uploadToBuffer(device, buffer, data, dataBytes)) {
            SDL_ReleaseGPUBuffer(device, buffer);
            return nullptr;
        }
        return buffer;
    }

    // 对源 surface 原始像素做一次轻量哈希：用于检测文字等原地修改的 surface 内容是否变化（每唯一 surface 每帧只算一次）。
    uint64_t hashSurface(const SDL_Surface* surface) {
        if (surface == nullptr || surface->pixels == nullptr) {
            return 0;
        }
        uint64_t hash = 1469598103934665603ULL;
        auto mixByte = [&hash](uint8_t b) {
            hash ^= static_cast<uint64_t>(b);
            hash *= 1099511628211ULL;
        };
        const int meta[4] = {surface->w, surface->h, surface->pitch, static_cast<int>(surface->format)};
        const auto* metaBytes = reinterpret_cast<const uint8_t*>(meta);
        for (size_t i = 0; i < sizeof(meta); ++i) mixByte(metaBytes[i]);
        const auto* pixels = static_cast<const uint8_t*>(surface->pixels);
        const size_t byteCount = static_cast<size_t>(surface->pitch) * static_cast<size_t>(surface->h);
        for (size_t i = 0; i < byteCount; ++i) mixByte(pixels[i]);
        return hash;
    }

    const SoftRecipe* findSoftRecipe(const Drawable2DFlag* drawable) {
        if (drawable == nullptr) return nullptr;
        const auto it = drawable->material.passRecipeMap.find("2dprocess");
        if (it != drawable->material.passRecipeMap.end()) {
            if (const auto* recipe = std::any_cast<SoftRecipe>(&it->second)) return recipe;
        }
        for (const auto& [key, value] : drawable->material.passRecipeMap) {
            (void)key;
            if (const auto* recipe = std::any_cast<SoftRecipe>(&value)) return recipe;
        }
        return nullptr;
    }

    bool isDrawableEnabled(ecs::Scene* scene, Entity entity) {
        const auto* enabled = ecs::getComponentPtr<ecs::Enabled>(scene, entity);
        // 未挂 Enabled 组件的精灵默认可见；显式 Enabled{false} 时隐藏（如方块闪烁跳帧）。
        return enabled == nullptr || enabled->value;
    }

    // 计算局部四边形矩形：优先取 Drawable2DFlag.mesh 中 VertexAttrib2D 的位置包围盒（兼容原 demo 自定义矩形），
    // 没有网格顶点时退化为以 surface 宽高（或 32x32）为尺寸、左上角为 (0,0) 的矩形。
    void computeLocalRect(const Drawable2DFlag* drawable, const SDL_Surface* surface,
                          float& minX, float& minY, float& w, float& h) {
        bool hasBounds = false;
        float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        if (drawable != nullptr) {
            for (const auto& value : drawable->mesh.vertices) {
                const auto* vertex = std::any_cast<VertexAttrib2D>(&value);
                if (vertex == nullptr) continue;
                if (!hasBounds) {
                    x0 = x1 = vertex->pos.x;
                    y0 = y1 = vertex->pos.y;
                    hasBounds = true;
                } else {
                    x0 = std::min(x0, vertex->pos.x);
                    x1 = std::max(x1, vertex->pos.x);
                    y0 = std::min(y0, vertex->pos.y);
                    y1 = std::max(y1, vertex->pos.y);
                }
            }
        }
        if (hasBounds && std::abs(x1 - x0) > 0.001f && std::abs(y1 - y0) > 0.001f) {
            minX = x0; minY = y0; w = x1 - x0; h = y1 - y0;
        } else if (surface != nullptr) {
            // 无自定义网格时以 Transform2DComp 位置为精灵中心：局部矩形 [-w/2..w/2] × [-h/2..h/2]
            w = static_cast<float>(surface->w);
            h = static_cast<float>(surface->h);
            minX = -w * 0.5f; minY = -h * 0.5f;
        } else {
            minX = -engine::config::kFallbackSpriteSize * 0.5f; minY = -engine::config::kFallbackSpriteSize * 0.5f;
            w = engine::config::kFallbackSpriteSize; h = engine::config::kFallbackSpriteSize;
        }
    }
}

namespace {
    struct Pipeline2DSpec {
        const char* name;
        const char* vertPath;
        const char* fragPath;
        Uint32 numFragUniforms;
        std::array<float, 8> defaultParams; // 2D 参数块 2 个 vec4（32B）
    };

    // 与 engine/assets/shader 下编译出的 .spv 一一对应；片元采样器固定 set=2,binding=0
    const Pipeline2DSpec kPipeline2DSpecs[] = {
        {"texture",      "assets/shader/texture.vert.spv", "assets/shader/texture.frag.spv",      0, {1, 1, 1, 1, 1, 0, 0, 0}},
        {"2d_tint",      "assets/shader/texture.vert.spv", "assets/shader/2d_tint.frag.spv",      1, {1, 1, 1, 1, 1, 0, 0, 0}},
        {"2d_grayscale", "assets/shader/texture.vert.spv", "assets/shader/2d_grayscale.frag.spv", 1, {1, 1, 1, 1, 1, 0, 0, 0}},
        {"2d_flash",     "assets/shader/texture.vert.spv", "assets/shader/2d_flash.frag.spv",     1, {1, 1, 1, 1, 0.8f, 0, 0, 0}},
    };

    const Pipeline2DSpec* findPipeline2DSpec(const std::string& name) {
        for (const auto& spec : kPipeline2DSpecs) {
            if (name == spec.name) return &spec;
        }
        return nullptr;
    }
}

Render2DPass::Render2DPass(SDL_GPUDevice* device, SDL_Window* window)
    : device(device), window(window) {
    pipelines["texture"] = getOrCreatePipeline("texture");
    SDL_GPUSamplerCreateInfo samplerInfo = {
        .min_filter = SDL_GPU_FILTER_LINEAR,
        .mag_filter = SDL_GPU_FILTER_LINEAR,
        .mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST,
        .address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
        .address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
        .address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE
    };
    sampler = SDL_CreateGPUSampler(device, &samplerInfo);
    createUnitQuad();

    whiteSurface = SDL_CreateSurface(1, 1, SDL_PIXELFORMAT_RGBA32);
    if (whiteSurface != nullptr) {
        SDL_FillSurfaceRect(whiteSurface, nullptr, SDL_MapSurfaceRGBA(whiteSurface, 255, 255, 255, 255));
    }
}

Render2DPass::~Render2DPass() {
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
    if (unitVertexBuffer != nullptr) {
        SDL_ReleaseGPUBuffer(device, unitVertexBuffer);
        unitVertexBuffer = nullptr;
    }
    if (unitIndexBuffer != nullptr) {
        SDL_ReleaseGPUBuffer(device, unitIndexBuffer);
        unitIndexBuffer = nullptr;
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
}

SDL_GPUGraphicsPipeline* Render2DPass::getOrCreatePipeline(const std::string& name) {
    if (const auto it = pipelines.find(name); it != pipelines.end()) {
        return it->second;
    }
    const Pipeline2DSpec* spec = findPipeline2DSpec(name);
    if (spec == nullptr) {
        throw std::runtime_error("未知的 2D shader_pipeline 名称: " + name);
    }
    SDL_GPUGraphicsPipeline* pipe = createPipeline(
        device, window, spec->vertPath, spec->fragPath, spec->numFragUniforms);
    if (pipe == nullptr) {
        throw std::runtime_error("2D 渲染管线创建失败: " + name);
    }
    pipelines.emplace(name, pipe);
    return pipe;
}

bool Render2DPass::createUnitQuad() {
    const GpuVertex2D vertices[4] = {
        {0.0f, 0.0f, 0.0f, 0.0f},
        {1.0f, 0.0f, 1.0f, 0.0f},
        {1.0f, 1.0f, 1.0f, 1.0f},
        {0.0f, 1.0f, 0.0f, 1.0f}
    };
    const Uint32 indices[6] = {0, 1, 2, 0, 2, 3};
    unitVertexBuffer = createAndUploadBuffer(device, SDL_GPU_BUFFERUSAGE_VERTEX, vertices, sizeof(vertices));
    unitIndexBuffer = createAndUploadBuffer(device, SDL_GPU_BUFFERUSAGE_INDEX, indices, sizeof(indices));
    return unitVertexBuffer != nullptr && unitIndexBuffer != nullptr;
}

SDL_GPUTexture* Render2DPass::ensureTexture(SDL_Surface* surface) {
    if (surface == nullptr || surface->w <= 0 || surface->h <= 0 || surface->pixels == nullptr) {
        return nullptr;
    }
    TextureEntry& entry = textures[surface];
    const uint64_t hash = hashSurface(surface);
    if (entry.texture != nullptr && entry.width == surface->w && entry.height == surface->h &&
        entry.pixelHash == hash) {
        return entry.texture;
    }

    SDL_Surface* rgba = SDL_ConvertSurface(surface, SDL_PIXELFORMAT_RGBA32);
    if (rgba == nullptr) {
        std::cerr << "2D 贴图格式转换失败：" << SDL_GetError() << std::endl;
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

    const size_t dataBytes = static_cast<size_t>(rgba->pitch) * rgba->h;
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
            std::memcpy(mapped, rgba->pixels, dataBytes);
            SDL_UnmapGPUTransferBuffer(device, transferBuffer);
            uploadCommandBuffer = SDL_AcquireGPUCommandBuffer(device);
        }
    }
    if (uploadCommandBuffer != nullptr) {
        SDL_GPUCopyPass* copyPass = SDL_BeginGPUCopyPass(uploadCommandBuffer);
        SDL_GPUTextureTransferInfo source = {
            .transfer_buffer = transferBuffer,
            .offset = 0,
            .pixels_per_row = static_cast<Uint32>(rgba->pitch / 4),
            .rows_per_layer = static_cast<Uint32>(rgba->h)
        };
        SDL_GPUTextureRegion destination = {
            .texture = targetTexture,
            .w = static_cast<Uint32>(rgba->w),
            .h = static_cast<Uint32>(rgba->h),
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
        entry.pixelHash = hash;
    } else if (needNewTexture && targetTexture != nullptr) {
        SDL_ReleaseGPUTexture(device, targetTexture);
    }
    return entry.texture;
}

void Render2DPass::draw(ecs::Scene* scene, SDL_GPUTexture* targetTexture, SDL_GPUCommandBuffer* commandBuffer,
                        bool clearTarget) {
    if (scene == nullptr || sampler == nullptr || targetTexture == nullptr ||
        unitVertexBuffer == nullptr || unitIndexBuffer == nullptr) {
        return;
    }
    if (!clearTarget) {
        // 叠加模式下若没有任何启用的 2D 精灵，直接返回（不开 RenderPass，保留 3D 画面）
        const auto drawable2dList = ecs::getEntities<Drawable2DFlag>(scene);
        bool anyVisible = false;
        for (Entity e : drawable2dList) {
            if (isDrawableEnabled(scene, e)) { anyVisible = true; break; }
        }
        if (!anyVisible) return;
    }

    // 1) 收集当前所有活体实体引用的源贴图（包括本帧 Enabled=false 闪烁隐藏的，避免贴图在闪烁期间反复销毁重建）。
    //    立即 destroyEntity 删除的实体不会出现在查询里，其独占纹理（如 Label）在本步清理 GPU 缓存。
    std::unordered_set<SDL_Surface*> usedSurfaces; // 全部为源 SDL_Surface* 非 const 指针
    const auto all2d = ecs::getEntities<Drawable2DFlag>(scene);
    usedSurfaces.reserve(all2d.size() + 1);
    for (Entity entity : all2d) {
        const auto* drawable = ecs::getComponentPtr<Drawable2DFlag>(scene, entity);
        if (const auto* recipe = findSoftRecipe(drawable)) {
            usedSurfaces.insert(recipe->surface != nullptr ? recipe->surface : whiteSurface);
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

    // 2) 在 BeginGPURenderPass 之前准备好所有需要的 GPU 纹理（上传像素不能在 render pass 内做）。
    for (SDL_Surface* surface : usedSurfaces) {
        ensureTexture(surface);
    }

    // 3) 计算相机投影与视图（沿用原 Upload2DPass 的 2D 约定：相机世界位置对应画面中心，2/W、2/H 缩放）。
    float captureW = 0.0f, captureH = 0.0f;
    glm::mat3 view(1.0f);
    const auto cameras2d = ecs::searchEntity<Camera2DComp>(scene);
    for (Entity cam : cameras2d) {
        const auto* cameraComp = ecs::getComponentPtr<Camera2DComp>(scene, cam);
        if (cameraComp != nullptr && cameraComp->captureWidth > 0 && cameraComp->captureHeight > 0) {
            captureW = cameraComp->captureWidth;
            captureH = cameraComp->captureHeight;
            if (const auto* cameraTransform = ecs::getComponentPtr<Transform2DComp>(scene, cam)) {
                const auto cameraWorld = TransformSceneUtil::computeLocalToWorldTransform(*cameraTransform, scene);
                view = Transform2DUtil::getReverseTransformToMatrix(cameraWorld);
            }
            break;
        }
    }
    if (captureW <= 0.0f || captureH <= 0.0f) {
        int pixelW = 0, pixelH = 0;
        if (!SDL_GetWindowSizeInPixels(window, &pixelW, &pixelH) || pixelW <= 0 || pixelH <= 0) {
            return;
        }
        captureW = static_cast<float>(pixelW);
        captureH = static_cast<float>(pixelH);
    }
    const glm::mat3 projection(
        2.0f / captureW, 0.0f, 0.0f,
        0.0f, 2.0f / captureH, 0.0f,
        0.0f, 0.0f, 1.0f);

    // 4) 收集可绘制实体并按 z_order 稳定排序。
    std::vector<std::pair<int, Entity>> entities;
    for (Entity entity : all2d) {
        auto* drawable = ecs::getComponentPtr<Drawable2DFlag>(scene, entity);
        if (drawable != nullptr && isDrawableEnabled(scene, entity) && findSoftRecipe(drawable) != nullptr) {
            entities.emplace_back(drawable->z_order, entity);
        }
    }
    std::stable_sort(entities.begin(), entities.end(),
                     [](const auto& a, const auto& b) { return a.first < b.first; });

    SDL_GPUColorTargetInfo colorTarget = {
        .texture = targetTexture,
        .clear_color = {0.0f, 0.0f, 0.0f, 1.0f},
        .load_op = clearTarget ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD,
        .store_op = SDL_GPU_STOREOP_STORE
    };
    SDL_GPURenderPass* renderPass = SDL_BeginGPURenderPass(commandBuffer, &colorTarget, 1, nullptr);
    if (renderPass == nullptr) {
        return;
    }
    const SDL_GPUBufferBinding vertexBinding = {.buffer = unitVertexBuffer, .offset = 0};
    SDL_BindGPUVertexBuffers(renderPass, 0, &vertexBinding, 1);
    const SDL_GPUBufferBinding indexBinding = {.buffer = unitIndexBuffer, .offset = 0};
    SDL_BindGPUIndexBuffer(renderPass, &indexBinding, SDL_GPU_INDEXELEMENTSIZE_32BIT);

    SDL_GPUGraphicsPipeline* boundPipeline = nullptr;
    for (const auto& [zOrder, entity] : entities) {
        (void)zOrder;
        auto* drawable = ecs::getComponentPtr<Drawable2DFlag>(scene, entity);
        if (drawable == nullptr || !isDrawableEnabled(scene, entity)) continue; // 同帧若被前置逻辑立即销毁也已过滤
        const SoftRecipe* recipe = findSoftRecipe(drawable);
        if (recipe == nullptr) continue;
        SDL_Surface* surface = recipe->surface != nullptr ? recipe->surface : whiteSurface;
        const auto texIt = textures.find(surface);
        if (texIt == textures.end() || texIt->second.texture == nullptr) continue;

        const std::string pipelineName = resolveShaderPipelineName(drawable->material, "texture");
        SDL_GPUGraphicsPipeline* pipe = getOrCreatePipeline(pipelineName);
        if (pipe != boundPipeline) {
            SDL_BindGPUGraphicsPipeline(renderPass, pipe);
            boundPipeline = pipe;
        }

        float minX = 0, minY = 0, w = engine::config::kFallbackSpriteSize, h = engine::config::kFallbackSpriteSize;
        computeLocalRect(drawable, surface, minX, minY, w, h);
        // localQuad：单位四边形 (u,v) -> (minX+u*w, maxY-v*h)。+Y 向上、UV v=0 在图片上方（对应原 leftUp 顶点 uv={0,0}）。
        const glm::mat3 localQuad(
            w, 0.0f, 0.0f,
            0.0f, -h, 0.0f,
            minX, minY + h, 1.0f);

        glm::mat3 modelMat(1.0f);
        if (const auto* transformComp = ecs::getComponentPtr<Transform2DComp>(scene, entity)) {
            const auto worldTransform = TransformSceneUtil::computeLocalToWorldTransform(*transformComp, scene);
            modelMat = Transform2DUtil::transformToMatrix(worldTransform);
        }
        const glm::mat3 mvp3 = projection * view * modelMat * localQuad;
        // 注意：2D 3x3 齐次矩阵的平移在列索引 2（mvp3[2][0..1]），转成 4x4 时必须放到第 3 列（mvp4[3][0..1]），
        // 否则平移会落进 Z 列，被 2D 顶点的 z=0 乘掉（表现为所有精灵叠在原点、丢失平移）。
        glm::mat4 mvp4(1.0f);
        mvp4[0][0] = mvp3[0][0]; mvp4[0][1] = mvp3[0][1];
        mvp4[1][0] = mvp3[1][0]; mvp4[1][1] = mvp3[1][1];
        mvp4[3][0] = mvp3[2][0]; mvp4[3][1] = mvp3[2][1];

        // 可选 UV 裁剪矩形（归一化 u0, v0, du, dv），默认整张图；供 srcrect 裁剪/历史记录滚动裁剪等实体复用。
        glm::vec4 uvRect(0.0f, 0.0f, 1.0f, 1.0f);
        if (const auto uvIt = drawable->material.passRecipeMap.find("uv_rect");
            uvIt != drawable->material.passRecipeMap.end()) {
            if (const auto* uv = std::any_cast<glm::vec4>(&uvIt->second)) {
                uvRect = *uv;
            }
        }
        struct Vertex2DUniform {
            glm::mat4 mvp;
            glm::vec4 uvRect;
        };
        const Vertex2DUniform vu{mvp4, uvRect};
        SDL_PushGPUVertexUniformData(commandBuffer, 0, &vu, sizeof(vu));

        if (const Pipeline2DSpec* spec = findPipeline2DSpec(pipelineName);
            spec != nullptr && spec->numFragUniforms > 0) {
            std::array<float, 16> defaults{};
            std::copy(std::begin(spec->defaultParams), std::end(spec->defaultParams), defaults.begin());
            const std::array<float, 16> params = resolveFragParams(drawable->material, defaults);
            SDL_PushGPUFragmentUniformData(commandBuffer, 0, params.data(), sizeof(float) * 8);
        }

        SDL_GPUTextureSamplerBinding textureBinding = {
            .texture = texIt->second.texture,
            .sampler = sampler
        };
        SDL_BindGPUFragmentSamplers(renderPass, 0, &textureBinding, 1);
        SDL_DrawGPUIndexedPrimitives(renderPass, 6, 1, 0, 0, 0);
    }
    SDL_EndGPURenderPass(renderPass);
}
