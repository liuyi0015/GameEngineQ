//
// Created by XL0002 on 2026/10/15.
//

#ifndef GAMEENGINEQ_DRAWABLEGPUMESH_H
#define GAMEENGINEQ_DRAWABLEGPUMESH_H
#include "SDL3/SDL_gpu.h"

//物体在GPU的资源位置
struct DrawableGPUMesh {
    SDL_GPUBuffer* vertexBuffer = nullptr;
    size_t vertexCount = 0;
    size_t vertexCapacityBytes = 0;
    Uint32 vertexOffset = 0;
    Uint32 vertexStride = 28; // 每顶点字节数：ColorVertex3D=28，Vertex3D=48

    SDL_GPUBuffer* indexBuffer = nullptr;
    size_t indexCount = 0;
    size_t indexCapacityBytes = 0;
    Uint32 indexOffset = 0;
    uint64_t revision = 0;
    uint64_t indexRevision = 0;
};
#endif //GAMEENGINEQ_DRAWABLEGPUMESH_H
