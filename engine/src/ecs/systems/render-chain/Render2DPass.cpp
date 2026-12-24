#include "Render2DPass.h"

#include <algorithm>
#include <cstring>
#include <iostream>
#include <utility>
#include <vector>

#include "../soft-render-blueprint/RenderComponents.h"
#include "../../Util.h"
#include "../../comps/RenderComponents.h"

namespace {
    SDL_GPUShader* loadShader(SDL_GPUDevice* device, const char* path, SDL_GPUShaderStage stage,
                              Uint32 numSamplers) {
        size_t codeSize = 0;
        void* code = SDL_LoadFile(path, &codeSize);
        if (code == nullptr) {
            std::cerr << "着色器加载失败 " << path << "：" << SDL_GetError() << std::endl;
            return nullptr;
        }
        SDL_GPUShaderCreateInfo createInfo = {
            .code_size = codeSize,
            .code = static_cast<Uint8*>(code),
            .entrypoint = "main",
            .format = SDL_GetGPUShaderFormats(device),
            .stage = stage,
            .num_samplers = numSamplers
        };
        SDL_GPUShader* shader = SDL_CreateGPUShader(device, &createInfo);
        SDL_free(code);
        if (shader == nullptr) {
            std::cerr << "着色器创建失败 " << path << "：" << SDL_GetError() << std::endl;
        }
        return shader;
    }

    SDL_GPUGraphicsPipeline* createPipeline(SDL_GPUDevice* device, SDL_Window* window) {
        SDL_GPUShader* vertexShader = loadShader(
            device, "shaders/texture.vert.spv", SDL_GPU_SHADERSTAGE_VERTEX, 0);
        SDL_GPUShader* fragmentShader = loadShader(
            device, "shaders/texture.frag.spv", SDL_GPU_SHADERSTAGE_FRAGMENT, 1);
        if (vertexShader == nullptr || fragmentShader == nullptr) {
            if (vertexShader != nullptr) SDL_ReleaseGPUShader(device, vertexShader);
            if (fragmentShader != nullptr) SDL_ReleaseGPUShader(device, fragmentShader);
            return nullptr;
        }

        SDL_GPUVertexAttribute attributes[] = {
            {
                .location = 0,
                .buffer_slot = 0,
                .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2,
                .offset = 0
            },
            {
                .location = 1,
                .buffer_slot = 0,
                .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2,
                .offset = sizeof(float) * 2
            }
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
        SDL_GPUColorTargetDescription colorTarget = {
            .format = SDL_GetGPUSwapchainTextureFormat(device, window)
        };
        SDL_GPUGraphicsPipelineTargetInfo targetInfo = {
            .color_target_descriptions = &colorTarget,
            .num_color_targets = 1,
            .has_depth_stencil_target = false
        };
        SDL_GPUGraphicsPipelineCreateInfo createInfo = {
            .vertex_shader = vertexShader,
            .fragment_shader = fragmentShader,
            .vertex_input_state = inputState,
            .primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
            .target_info = targetInfo
        };
        SDL_GPUGraphicsPipeline* pipeline = SDL_CreateGPUGraphicsPipeline(device, &createInfo);
        SDL_ReleaseGPUShader(device, vertexShader);
        SDL_ReleaseGPUShader(device, fragmentShader);
        if (pipeline == nullptr) {
            std::cerr << "2D 渲染管线创建失败：" << SDL_GetError() << std::endl;
        }
        return pipeline;
    }
}

Render2DPass::Render2DPass(SDL_GPUDevice* device, SDL_Window* window)
    : device(device), window(window) {
    pipeline = createPipeline(device, window);
    SDL_GPUSamplerCreateInfo samplerInfo = {
        .min_filter = SDL_GPU_FILTER_LINEAR,
        .mag_filter = SDL_GPU_FILTER_LINEAR,
        .mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST,
        .address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
        .address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
        .address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE
    };
    sampler = SDL_CreateGPUSampler(device, &samplerInfo);
}

Render2DPass::~Render2DPass() {
    for (auto& [entity, entry] : textures) {
        if (entry.texture != nullptr) {
            SDL_ReleaseGPUTexture(device, entry.texture);
        }
    }
    if (sampler != nullptr) {
        SDL_ReleaseGPUSampler(device, sampler);
    }
    if (pipeline != nullptr) {
        SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
    }
}

SDL_GPUTexture* Render2DPass::ensureTexture(Entity entity, SDL_Surface* surface) {
    if (surface == nullptr || surface->w <= 0 || surface->h <= 0) {
        return nullptr;
    }
    TextureEntry& entry = textures[entity];
    if (entry.texture != nullptr && entry.source == surface &&
        entry.width == surface->w && entry.height == surface->h) {
        return entry.texture;
    }

    SDL_Surface* rgba = SDL_ConvertSurface(surface, SDL_PIXELFORMAT_RGBA32);
    if (rgba == nullptr) {
        std::cerr << "2D 贴图格式转换失败：" << SDL_GetError() << std::endl;
        return nullptr;
    }

    if (entry.texture == nullptr || entry.width != surface->w || entry.height != surface->h) {
        if (entry.texture != nullptr) {
            SDL_ReleaseGPUTexture(device, entry.texture);
        }
        SDL_GPUTextureCreateInfo textureInfo = {
            .type = SDL_GPU_TEXTURETYPE_2D,
            .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
            .usage = SDL_GPU_TEXTUREUSAGE_SAMPLER,
            .width = static_cast<Uint32>(surface->w),
            .height = static_cast<Uint32>(surface->h),
            .layer_count_or_depth = 1,
            .num_levels = 1
        };
        entry.texture = SDL_CreateGPUTexture(device, &textureInfo);
        entry.width = surface->w;
        entry.height = surface->h;
    }
    if (entry.texture == nullptr) {
        SDL_DestroySurface(rgba);
        return nullptr;
    }

    const size_t dataBytes = static_cast<size_t>(rgba->pitch) * rgba->h;
    SDL_GPUTransferBufferCreateInfo transferInfo = {
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
        .size = static_cast<Uint32>(dataBytes)
    };
    SDL_GPUTransferBuffer* transferBuffer = SDL_CreateGPUTransferBuffer(device, &transferInfo);
    SDL_GPUCommandBuffer* commandBuffer = nullptr;
    if (transferBuffer != nullptr) {
        void* mapped = SDL_MapGPUTransferBuffer(device, transferBuffer, false);
        if (mapped != nullptr) {
            std::memcpy(mapped, rgba->pixels, dataBytes);
            SDL_UnmapGPUTransferBuffer(device, transferBuffer);
            commandBuffer = SDL_AcquireGPUCommandBuffer(device);
        }
    }

    if (commandBuffer != nullptr) {
        SDL_GPUCopyPass* copyPass = SDL_BeginGPUCopyPass(commandBuffer);
        SDL_GPUTextureTransferInfo source = {
            .transfer_buffer = transferBuffer,
            .offset = 0,
            .pixels_per_row = static_cast<Uint32>(rgba->pitch / 4),
            .rows_per_layer = static_cast<Uint32>(rgba->h)
        };
        SDL_GPUTextureRegion destination = {
            .texture = entry.texture,
            .w = static_cast<Uint32>(rgba->w),
            .h = static_cast<Uint32>(rgba->h),
            .d = 1
        };
        SDL_UploadToGPUTexture(copyPass, &source, &destination, false);
        SDL_EndGPUCopyPass(copyPass);
        if (SDL_SubmitGPUCommandBuffer(commandBuffer)) {
            entry.source = surface;
        }
    }

    if (transferBuffer != nullptr) {
        SDL_ReleaseGPUTransferBuffer(device, transferBuffer);
    }
    SDL_DestroySurface(rgba);
    return entry.source == surface ? entry.texture : nullptr;
}

void Render2DPass::draw(ecs::Scene* scene, SDL_GPUTexture* targetTexture,
                        SDL_GPUCommandBuffer* commandBuffer,
                        const std::unordered_map<Entity, DrawableGPUMesh>& drawableMeshes) {
    if (pipeline == nullptr || sampler == nullptr || targetTexture == nullptr) {
        return;
    }

    SDL_GPUColorTargetInfo colorTarget = {
        .texture = targetTexture,
        .clear_color = {0.0f, 0.0f, 0.0f, 1.0f},
        .load_op = SDL_GPU_LOADOP_CLEAR,
        .store_op = SDL_GPU_STOREOP_STORE
    };
    SDL_GPURenderPass* renderPass = SDL_BeginGPURenderPass(commandBuffer, &colorTarget, 1, nullptr);
    if (renderPass == nullptr) {
        return;
    }
    SDL_BindGPUGraphicsPipeline(renderPass, pipeline);

    std::vector<std::pair<int, Entity>> entities;
    for (const Entity entity : ecs::getEntities<Drawable2DFlag>(scene)) {
        auto* drawable = ecs::getComponentPtr<Drawable2DFlag>(scene, entity);
        if (drawable != nullptr && drawableMeshes.contains(entity)) {
            entities.emplace_back(drawable->z_order, entity);
        }
    }
    std::stable_sort(entities.begin(), entities.end(),
                     [](const auto& a, const auto& b) { return a.first < b.first; });

    for (const auto& [zOrder, entity] : entities) {
        auto* drawable = ecs::getComponentPtr<Drawable2DFlag>(scene, entity);
        const auto recipeIt = drawable->material.passRecipeMap.find("2dprocess");
        if (recipeIt == drawable->material.passRecipeMap.end()) {
            continue;
        }
        const auto* recipe = std::any_cast<SoftRecipe>(&recipeIt->second);
        if (recipe == nullptr) {
            continue;
        }
        SDL_GPUTexture* texture = ensureTexture(entity, recipe->surface);
        if (texture == nullptr) {
            continue;
        }

        const DrawableGPUMesh& gpuMesh = drawableMeshes.at(entity);
        SDL_GPUBufferBinding vertexBinding = {
            .buffer = gpuMesh.vertexBuffer,
            .offset = gpuMesh.vertexOffset
        };
        SDL_BindGPUVertexBuffers(renderPass, 0, &vertexBinding, 1);
        SDL_GPUBufferBinding indexBinding = {
            .buffer = gpuMesh.indexBuffer,
            .offset = gpuMesh.indexOffset
        };
        SDL_BindGPUIndexBuffer(renderPass, &indexBinding, SDL_GPU_INDEXELEMENTSIZE_32BIT);
        SDL_GPUTextureSamplerBinding textureBinding = {
            .texture = texture,
            .sampler = sampler
        };
        SDL_BindGPUFragmentSamplers(renderPass, 0, &textureBinding, 1);
        SDL_DrawGPUIndexedPrimitives(renderPass, gpuMesh.indexCount, 1, 0, 0, 0);
    }
    SDL_EndGPURenderPass(renderPass);
}
