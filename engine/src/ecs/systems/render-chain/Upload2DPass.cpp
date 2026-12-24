#include "Upload2DPass.h"

#include <stdexcept>
#include <vector>

#include "../soft-render-blueprint/RenderComponents.h"
#include "../../Util.h"
#include "../../comps/RenderComponents.h"
#include "../../util/TransformSceneUtil.h"
#include "../../../transform/transform2d/Transform2DUtil.h"

namespace {
    struct GpuVertex2D {
        glm::vec2 pos;
        glm::vec2 uv;
    };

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
        memcpy(transferData, data, dataBytes);
        SDL_UnmapGPUTransferBuffer(device, transferBuffer);

        SDL_GPUCommandBuffer* commandBuffer = SDL_AcquireGPUCommandBuffer(device);
        if (commandBuffer == nullptr) {
            SDL_ReleaseGPUTransferBuffer(device, transferBuffer);
            return false;
        }
        SDL_GPUCopyPass* copyPass = SDL_BeginGPUCopyPass(commandBuffer);
        SDL_GPUTransferBufferLocation source = {
            .transfer_buffer = transferBuffer,
            .offset = 0
        };
        SDL_GPUBufferRegion destination = {
            .buffer = buffer,
            .offset = 0,
            .size = static_cast<Uint32>(dataBytes)
        };
        SDL_UploadToGPUBuffer(copyPass, &source, &destination, false);
        SDL_EndGPUCopyPass(copyPass);
        const bool submitted = SDL_SubmitGPUCommandBuffer(commandBuffer);
        SDL_ReleaseGPUTransferBuffer(device, transferBuffer);
        return submitted;
    }

    SDL_GPUBuffer* createAndUploadBuffer(SDL_GPUDevice* device, SDL_GPUBufferUsageFlags usage,
                                         const void* data, size_t dataBytes) {
        if (data == nullptr || dataBytes == 0) {
            return nullptr;
        }
        SDL_GPUBufferCreateInfo createInfo = {
            .usage = usage,
            .size = static_cast<Uint32>(dataBytes)
        };
        SDL_GPUBuffer* buffer = SDL_CreateGPUBuffer(device, &createInfo);
        if (buffer != nullptr && !uploadToBuffer(device, buffer, data, dataBytes)) {
            SDL_ReleaseGPUBuffer(device, buffer);
            return nullptr;
        }
        return buffer;
    }
}

void Upload2DPass::uploadData(ecs::Scene* scene,
                              std::unordered_map<Entity, DrawableGPUMesh>& drawableMeshes) {
    const auto cameras = ecs::searchEntity<Camera2DComp>(scene);
    if (cameras.empty()) {
        return;
    }
    const Entity camera = cameras.front();
    auto* cameraComp = ecs::getComponentPtr<Camera2DComp>(scene, camera);
    auto* cameraTransform = ecs::getComponentPtr<Transform2DComp>(scene, camera);
    if (cameraComp == nullptr || cameraTransform == nullptr ||
        cameraComp->captureWidth <= 0 || cameraComp->captureHeight <= 0) {
        return;
    }

    const auto cameraWorld = TransformSceneUtil::computeLocalToWorldTransform(*cameraTransform, scene);
    const auto view = Transform2DUtil::getReverseTransformToMatrix(cameraWorld);
    const glm::mat3 projection(
        2.0f / cameraComp->captureWidth, 0, 0,
        0, 2.0f / cameraComp->captureHeight, 0,
        0, 0, 1
    );

    for (const Entity entity : ecs::getEntities<Drawable2DFlag>(scene)) {
        auto* drawable = ecs::getComponentPtr<Drawable2DFlag>(scene, entity);
        auto* transform = ecs::getComponentPtr<Transform2DComp>(scene, entity);
        if (drawable == nullptr || transform == nullptr ||
            drawable->mesh.vertices.empty() || drawable->mesh.indices.empty()) {
            continue;
        }

        const auto world = TransformSceneUtil::computeLocalToWorldTransform(*transform, scene);
        const glm::mat3 mvp = projection * view * Transform2DUtil::transformToMatrix(world);
        std::vector<GpuVertex2D> vertices;
        vertices.reserve(drawable->mesh.vertices.size());
        for (const auto& value : drawable->mesh.vertices) {
            const auto* vertex = std::any_cast<VertexAttrib2D>(&value);
            if (vertex == nullptr) {
                throw std::runtime_error("Upload2DPass 只支持 VertexAttrib2D 顶点");
            }
            const glm::vec3 ndc = mvp * glm::vec3(vertex->pos, 1.0f);
            vertices.push_back({glm::vec2(ndc), vertex->uv});
        }

        DrawableGPUMesh gpuMesh = {};
        gpuMesh.vertexBuffer = createAndUploadBuffer(
            device, SDL_GPU_BUFFERUSAGE_VERTEX, vertices.data(), vertices.size() * sizeof(GpuVertex2D));
        gpuMesh.vertexCount = vertices.size();
        gpuMesh.vertexOffset = 0;
        gpuMesh.indexBuffer = createAndUploadBuffer(
            device, SDL_GPU_BUFFERUSAGE_INDEX, drawable->mesh.indices.data(),
            drawable->mesh.indices.size() * sizeof(glm::ivec3));
        gpuMesh.indexCount = drawable->mesh.indices.size() * 3;
        gpuMesh.indexOffset = 0;

        if (gpuMesh.vertexBuffer != nullptr && gpuMesh.indexBuffer != nullptr) {
            drawableMeshes.insert_or_assign(entity, gpuMesh);
        } else {
            if (gpuMesh.vertexBuffer != nullptr) {
                SDL_ReleaseGPUBuffer(device, gpuMesh.vertexBuffer);
            }
            if (gpuMesh.indexBuffer != nullptr) {
                SDL_ReleaseGPUBuffer(device, gpuMesh.indexBuffer);
            }
        }
    }
}
