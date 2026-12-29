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

static std::vector<uint32_t> flattenIndices(const std::vector<Indice>& indices) {
    // glm::ivec3 显式展开为连续 uint32 索引流，避免向量对齐填充导致索引错位
    std::vector<uint32_t> flatIndices;
    flatIndices.reserve(indices.size() * 3);
    for (const auto& tri : indices) {
        flatIndices.push_back(static_cast<uint32_t>(tri.x));
        flatIndices.push_back(static_cast<uint32_t>(tri.y));
        flatIndices.push_back(static_cast<uint32_t>(tri.z));
    }
    return flatIndices;
}

static SDL_GPUBuffer *uploadIndexToNewBuffer(SDL_GPUDevice *device, const std::vector<Indice>& indices) {
    if (indices.empty()) return nullptr;
    const std::vector<uint32_t> flatIndices = flattenIndices(indices);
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

    // 2) 增量同步：静态网格继续零开销复用；动态网格按显式版本重传，容量足够时复用原 GPU Buffer。
    for (const Entity entity : ecs::getEntities<Drawable3DFlag>(scene)) {
        auto* drawableFlag = ecs::getComponentPtr<Drawable3DFlag>(scene, entity);
        if (drawableFlag == nullptr) continue;

        const Mesh& mesh = drawableFlag->mesh;
        const size_t newVertexCount = mesh.vertexCount();
        const size_t newIndexCount = mesh.indices.size() * 3;
        const auto existing = drawableMeshes.find(entity);
        if (existing != drawableMeshes.end() && existing->second.vertexCount == newVertexCount &&
            existing->second.indexCount == newIndexCount && existing->second.revision == mesh.revision &&
            existing->second.indexRevision == mesh.indexRevision &&
            (existing->second.vertexStride == mesh.packedStride || !mesh.hasPackedVertices())) {
            continue;
        }

        DrawableGPUMesh gpuMesh = existing != drawableMeshes.end() ? existing->second : DrawableGPUMesh{};
        const bool reuseVertexBuffer = existing != drawableMeshes.end() && mesh.hasPackedVertices() &&
            gpuMesh.vertexBuffer != nullptr && gpuMesh.vertexStride == mesh.packedStride &&
            gpuMesh.vertexCapacityBytes >= mesh.packedVertices.size();
        if (reuseVertexBuffer) {
            uploadToBuffer(device, gpuMesh.vertexBuffer, 0, mesh.packedVertices.data(), mesh.packedVertices.size());
            gpuMesh.vertexCount = newVertexCount;
            gpuMesh.vertexStride = mesh.packedStride;
        } else {
            SDL_GPUBuffer* oldVertexBuffer = gpuMesh.vertexBuffer;
            gpuMesh.vertexBuffer = nullptr;
            if (mesh.hasPackedVertices()) {
                gpuMesh.vertexBuffer = uploadPackedVertexData(device, mesh.packedVertices, mesh.packedStride,
                                                              gpuMesh.vertexCount, gpuMesh.vertexStride);
            } else {
                gpuMesh.vertexBuffer = uploadVertexData(device, mesh.vertices,
                                                        gpuMesh.vertexCount, gpuMesh.vertexStride);
            }
            gpuMesh.vertexCapacityBytes = newVertexCount * gpuMesh.vertexStride;
            if (oldVertexBuffer != nullptr) SDL_ReleaseGPUBuffer(device, oldVertexBuffer);
        }
        gpuMesh.vertexOffset = 0;
        gpuMesh.revision = mesh.revision;

        if (existing == drawableMeshes.end() || gpuMesh.indexCount != newIndexCount ||
            gpuMesh.indexRevision != mesh.indexRevision) {
            const size_t newIndexBytes = newIndexCount * sizeof(uint32_t);
            if (gpuMesh.indexBuffer != nullptr && gpuMesh.indexCapacityBytes >= newIndexBytes && newIndexBytes > 0) {
                const std::vector<uint32_t> flatIndices = flattenIndices(mesh.indices);
                uploadToBuffer(device, gpuMesh.indexBuffer, 0, flatIndices.data(), newIndexBytes);
            } else {
                SDL_GPUBuffer* oldIndexBuffer = gpuMesh.indexBuffer;
                gpuMesh.indexBuffer = uploadIndexToNewBuffer(device, mesh.indices);
                gpuMesh.indexCapacityBytes = newIndexBytes;
                if (oldIndexBuffer != nullptr) SDL_ReleaseGPUBuffer(device, oldIndexBuffer);
            }
            gpuMesh.indexCount = newIndexCount;
            gpuMesh.indexRevision = mesh.indexRevision;
        }
        gpuMesh.indexOffset = 0;

        if (existing != drawableMeshes.end()) existing->second = gpuMesh;
        else drawableMeshes.emplace(entity, gpuMesh);
    }
}
