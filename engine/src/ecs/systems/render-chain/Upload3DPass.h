//
// Created by XL0002 on 2026/10/15.
//

#ifndef GAMEENGINEQ_UPLOAD3DPASS_H
#define GAMEENGINEQ_UPLOAD3DPASS_H
#include "DrawableGPUMesh.h"
#include "SDL3/SDL_gpu.h"
#include "../../Scene.h"
#include "glm/vec2.hpp"
#include "glm/vec3.hpp"
#include "glm/vec4.hpp"
#include <cstddef>

struct ColorVertex3D {
    glm::vec3 pos;
    glm::vec4 color;
};
static_assert(sizeof(ColorVertex3D) == sizeof(float) * 7 && offsetof(ColorVertex3D, color) == 12,
              "ColorVertex3D 必须与 28B 顶点缓冲布局一致");

// 标准 3D 顶点（位置 + 颜色 + 平滑法线 + UV），用于 3d_tex_* 等带法线/贴图管线。
// 字段顺序保持前 28 字节与 ColorVertex3D 完全一致（location 0=pos, 1=color），扩展 location 2=normal, 3=uv。
struct Vertex3D {
    glm::vec3 pos{0.0f};
    glm::vec4 color{1.0f, 1.0f, 1.0f, 1.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    glm::vec2 uv{0.0f, 0.0f};
};
static_assert(sizeof(Vertex3D) == sizeof(float) * 12 && offsetof(Vertex3D, normal) == 28 &&
              offsetof(Vertex3D, uv) == 40, "Vertex3D 必须与 48B 顶点缓冲布局一致");

using Indice=glm::ivec3;
class Upload3DPass {
private:
    SDL_GPUDevice* device;
public:
    Upload3DPass(SDL_GPUDevice *device):device(device) {};
    // 增量同步场景 3D 网格到 GPU 缓存：新增实体上传、顶点数变化重传、已销毁/无组件实体释放缓冲（幂等）。
    void uploadData(ecs::Scene *scene, std::unordered_map<Entity, DrawableGPUMesh> &drawableMeshes);
};


#endif //GAMEENGINEQ_UPLOAD3DPASS_H
