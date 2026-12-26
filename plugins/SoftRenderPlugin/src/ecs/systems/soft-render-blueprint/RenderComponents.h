//
// Created by XL0002 on 2026/7/22.
//

#ifndef GAMEENGINE_RENDERCOMPONENTS_H
#define GAMEENGINE_RENDERCOMPONENTS_H
#include <string>
#include <vector>
#include "SDL3/SDL_pixels.h"
#include "glm/glm.hpp"
#include "renderer/soft-render/GpuSimulator.h"
#include "ecs/comps/RenderComponents.h"


//后面可能分成不同的材质类型
// SoftRecipe 与 VertexAttrib2D 已归入核心 ecs/comps/RenderComponents.h（上方已包含），此处保留 Uniform2D/Mesh2D 等软渲染专属类型。
// 注意：各 Uniform 中的 texture 均为非拥有借用指针（由 Render2DProcess / Render3DProcess 的贴图缓存持有），
// 因此析构不 delete，避免每帧每个实体重复深拷贝整张 SDL_Surface 的像素缓冲。
struct Uniform2D:Uniform {
    ColorBuffer* texture = nullptr;
    glm::mat3 mvpMatrix{1.0f};
};
struct Mesh2D {
    std::vector<VertexAttrib2D> vertices;
    std::vector<glm::ivec3> indices;
};


struct VertexAttrib3D {
    glm::vec3 pos;//w要留下做透视除法和裁剪
    glm::vec2 uv{0.0f};
    glm::vec4 color{1.0f};
    glm::vec3 normal{0.0f};
};
struct Mesh3D {
    std::vector<VertexAttrib3D> vertices;
    std::vector<glm::ivec3> indices;
};
struct Uniform3D:Uniform {
    glm::mat4 mvpMatrix{1.0f};
    glm::mat4 modelMatrix{1.0f};
    glm::mat4 viewMatrix{1.0f};
    glm::vec3 cameraWorldPos{0.0f};
    ColorBuffer* texture = nullptr; // 非拥有借用
};
struct DirectionalLight {
    glm::vec3 direction;
    glm::vec3 color;
    float intensity;
};
struct UniformLight3D:Uniform {
    glm::mat4 mvpMatrix;
    glm::vec3 viewDirection;//视线方向
    std::vector<DirectionalLight> lights;
    float albedoStrength;//漫反射强度
    float specularStrength;//高光（镜面反射）强度
    float shininess;//光泽度
    float ambientStrength;//环境光强度
    ColorBuffer* texture = nullptr; // 非拥有借用
};
#endif //GAMEENGINE_RENDERCOMPONENTS_H
