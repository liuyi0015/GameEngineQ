//
// Created by XL0002 on 2026/10/15.
//

#include "Upload3DPass.h"
#include "../../Util.h"
#include "../../comps/RenderComponents.h"

#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <typeinfo>

//上传过程并不关心数据含义
static void uploadToBuffer(SDL_GPUDevice *device,SDL_GPUBuffer* buffer,size_t dstOffset,const void* data, size_t dataBytes) {
    if (buffer == nullptr || data == nullptr || dataBytes == 0) {
        return;
    }
    // 顶点缓冲区数据上传（1）创建传输缓冲区，内存区
    SDL_GPUTransferBufferCreateInfo tboCreateInfo = {
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
        .size = static_cast<Uint32>(dataBytes)
    };
    SDL_GPUTransferBuffer* transferBuffer = SDL_CreateGPUTransferBuffer(device, &tboCreateInfo);
    if (transferBuffer == nullptr) {
        throw std::runtime_error(std::string("3D 传输缓冲区创建失败: ") + SDL_GetError());
    }

    // 顶点缓冲区数据上传（2）顶点数据复制到传输缓冲区
    void* transferData = SDL_MapGPUTransferBuffer(device, transferBuffer, false);
    if (transferData == nullptr) {
        SDL_ReleaseGPUTransferBuffer(device, transferBuffer);
        throw std::runtime_error(std::string("3D 传输缓冲区映射失败: ") + SDL_GetError());
    }
    memcpy(transferData, data, dataBytes);
    SDL_UnmapGPUTransferBuffer(device, transferBuffer);

    // 顶点缓冲区数据上传（3）创建“上传用”命令缓冲区，开始复制过程
    SDL_GPUCommandBuffer* uploadCommandBuffer = SDL_AcquireGPUCommandBuffer(device);
    SDL_GPUCopyPass* copyPass = uploadCommandBuffer != nullptr
        ? SDL_BeginGPUCopyPass(uploadCommandBuffer) : nullptr;
    if (copyPass == nullptr) {
        if (uploadCommandBuffer != nullptr) SDL_CancelGPUCommandBuffer(uploadCommandBuffer);
        SDL_ReleaseGPUTransferBuffer(device, transferBuffer);
        throw std::runtime_error(std::string("3D 上传 CopyPass 创建失败: ") + SDL_GetError());
    }

    // 顶点缓冲区数据上传（4）将整块传输缓冲区的内容上传到顶点缓冲区
    SDL_GPUTransferBufferLocation location = {
        .transfer_buffer = transferBuffer,
        .offset = 0
    };
    SDL_GPUBufferRegion region = {
        .buffer = buffer,
        .offset = static_cast<Uint32>(dstOffset),
        .size = static_cast<Uint32>(dataBytes)
    };
    SDL_UploadToGPUBuffer(copyPass, &location, &region, false);

    // 顶点缓冲区数据上传（5）结束复制过程，提交“上传用”命令缓冲区，释放传输缓冲区
    SDL_EndGPUCopyPass(copyPass);
    SDL_SubmitGPUCommandBuffer(uploadCommandBuffer);
    SDL_ReleaseGPUTransferBuffer(device, transferBuffer);
}

static SDL_GPUBuffer* createBufferWithBytes(SDL_GPUDevice* device, SDL_GPUBufferUsageFlags usage,
                                            size_t byteSize) {
    if (byteSize == 0) {
        return nullptr;
    }
    SDL_GPUBufferCreateInfo bufferInfo = {
        .usage = usage,
        .size = static_cast<Uint32>(byteSize) // 按实际字节数分配，不再写死固定容量
    };
    SDL_GPUBuffer* buffer = SDL_CreateGPUBuffer(device, &bufferInfo);
    if (buffer == nullptr) {
        throw std::runtime_error(std::string("3D GPU 缓冲区创建失败: ") + SDL_GetError());
    }
    return buffer;
}

template <typename T>
static SDL_GPUBuffer* uploadTypedVertices(SDL_GPUDevice* device,
                                          const std::vector<std::any>& vertices, Uint32& outStride) {
    std::vector<T> tmp;
    tmp.reserve(vertices.size());
    for (const auto& a : vertices) {
        // 元素类型与首个不一致时由 std::any_cast 直接抛 bad_any_cast，不静默混排
        tmp.push_back(std::any_cast<T>(a));
    }
    const size_t bytes = tmp.size() * sizeof(T);
    SDL_GPUBuffer* buffer = createBufferWithBytes(device, SDL_GPU_BUFFERUSAGE_VERTEX, bytes);
    uploadToBuffer(device, buffer, 0, tmp.data(), bytes);
    outStride = static_cast<Uint32>(sizeof(T));
    return buffer;
}

static SDL_GPUBuffer* uploadPackedVertexData(SDL_GPUDevice* device,
                                                const std::vector<uint8_t>& packedBytes, uint32_t stride,
                                                size_t& outCount, Uint32& outStride) {
    if (stride != sizeof(ColorVertex3D) && stride != sizeof(Vertex3D)) {
        throw std::runtime_error("Upload3DPass: packedVertices 步长非法（仅支持 ColorVertex3D 28B 或 Vertex3D 48B）");
    }
    if (packedBytes.size() % stride != 0) {
        throw std::runtime_error("Upload3DPass: packedVertices 字节数不是步长的整数倍");
    }
    outCount = packedBytes.size() / stride;
    outStride = stride;
    SDL_GPUBuffer* buffer = createBufferWithBytes(device, SDL_GPU_BUFFERUSAGE_VERTEX, packedBytes.size());
    uploadToBuffer(device, buffer, 0, packedBytes.data(), packedBytes.size());
    return buffer;
}

static SDL_GPUBuffer* uploadVertexData(SDL_GPUDevice* device,
                                       const std::vector<std::any>& vertices,
                                       size_t& outCount, Uint32& outStride) {
    outCount = vertices.size();
    outStride = static_cast<Uint32>(sizeof(ColorVertex3D));
    if (vertices.empty()) {
        return nullptr;
    }
    if (std::any_cast<ColorVertex3D>(&vertices[0]) != nullptr) {
        return uploadTypedVertices<ColorVertex3D>(device, vertices, outStride);
    }
    if (std::any_cast<Vertex3D>(&vertices[0]) != nullptr) {
        return uploadTypedVertices<Vertex3D>(device, vertices, outStride);
    }
    throw std::runtime_error("Upload3DPass: 不支持的顶点类型（仅支持 ColorVertex3D 或 Vertex3D）");
}

static SDL_GPUBuffer *uploadIndexToNewBuffer(SDL_GPUDevice *device, const std::vector<Indice>& indices) {
    if (indices.empty()) {
        return nullptr;
    }
    // glm::ivec3 显式展开为连续 uint32 索引流，避免向量对齐填充导致索引错位
    std::vector<uint32_t> flatIndices;
    flatIndices.reserve(indices.size() * 3);
    for (const auto& tri : indices) {
        flatIndices.push_back(static_cast<uint32_t>(tri.x));
        flatIndices.push_back(static_cast<uint32_t>(tri.y));
        flatIndices.push_back(static_cast<uint32_t>(tri.z));
    }
    const size_t bytes = flatIndices.size() * sizeof(uint32_t);
    SDL_GPUBuffer* indexBuffer = createBufferWithBytes(device, SDL_GPU_BUFFERUSAGE_INDEX, bytes);
    uploadToBuffer(device, indexBuffer, 0, flatIndices.data(), bytes);
    return indexBuffer;
}

void Upload3DPass::uploadData(ecs::Scene *scene,std::unordered_map<Entity, DrawableGPUMesh>& drawableMeshes) {
    if (scene == nullptr) return;

    // 1) 清理已销毁实体或已移除 Drawable3DFlag 组件的 GPU 缓冲，释放显存
    for (auto it = drawableMeshes.begin(); it != drawableMeshes.end();) {
        const Entity entity = it->first;
        const bool hasDrawable = ecs::isEntityAlive(scene, entity) &&
            ecs::getComponentPtr<Drawable3DFlag>(scene, entity) != nullptr;
        if (!hasDrawable) {
            if (it->second.vertexBuffer != nullptr) SDL_ReleaseGPUBuffer(device, it->second.vertexBuffer);
            if (it->second.indexBuffer != nullptr) SDL_ReleaseGPUBuffer(device, it->second.indexBuffer);
            it = drawableMeshes.erase(it);
        } else {
            ++it;
        }
    }

    // 2) 增量同步：仅对新增实体或顶点数发生变化的实体上传顶点/索引，避免每帧重复上传静态网格
    for (const Entity entity : ecs::getEntities<Drawable3DFlag>(scene)) {
        auto* drawableFlag = ecs::getComponentPtr<Drawable3DFlag>(scene, entity);
        if (drawableFlag == nullptr) continue;

        const Mesh& mesh = drawableFlag->mesh;
        const size_t newVertexCount = mesh.vertexCount();
        const auto existing = drawableMeshes.find(entity);
        if (existing != drawableMeshes.end() && existing->second.vertexCount == newVertexCount &&
            (existing->second.vertexStride == mesh.packedStride || !mesh.hasPackedVertices())) {
            continue; // 网格未变，复用已有 GPU 缓冲
        }

        DrawableGPUMesh gpuMesh{};
        if (mesh.hasPackedVertices()) {
            gpuMesh.vertexBuffer = uploadPackedVertexData(device, mesh.packedVertices, mesh.packedStride,
                                                          gpuMesh.vertexCount, gpuMesh.vertexStride);
        } else {
            gpuMesh.vertexBuffer = uploadVertexData(device, mesh.vertices,
                                                    gpuMesh.vertexCount, gpuMesh.vertexStride);
        }
        gpuMesh.vertexOffset = 0;
        gpuMesh.indexBuffer = uploadIndexToNewBuffer(device, drawableFlag->mesh.indices);
        gpuMesh.indexCount = drawableFlag->mesh.indices.size() * 3;
        gpuMesh.indexOffset = 0;

        if (existing != drawableMeshes.end()) {
            if (existing->second.vertexBuffer != nullptr) SDL_ReleaseGPUBuffer(device, existing->second.vertexBuffer);
            if (existing->second.indexBuffer != nullptr) SDL_ReleaseGPUBuffer(device, existing->second.indexBuffer);
            existing->second = gpuMesh;
        } else {
            drawableMeshes.emplace(entity, gpuMesh);
        }
    }
}
