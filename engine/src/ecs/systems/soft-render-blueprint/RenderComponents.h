//
// Created by XL0002 on 2026/7/22.
//

#ifndef GAMEENGINE_RENDERCOMPONENTS_H
#define GAMEENGINE_RENDERCOMPONENTS_H
#include <string>
#include <vector>
#include "SDL3/SDL_pixels.h"
#include "glm/glm.hpp"
#include "../../../renderer/soft-render/GpuSimulator.h"


//后面可能分成不同的材质类型
struct SoftRecipe {
    std::string pipeline_name;
    SDL_Color color;
    SDL_Surface* surface;
};


struct VertexAttrib2D {//每个顶点各自的数据
    glm::vec2 pos;// ndc
    glm::vec2 uv;
    glm::vec4 color;
};
struct Uniform2D:Uniform {
    ColorBuffer* texture = nullptr;
    glm::mat3 mvpMatrix;
    ~Uniform2D() override {
        delete texture;
    }

};
struct Mesh2D {
    std::vector<VertexAttrib2D> vertices;
    std::vector<glm::ivec3> indices;
};


struct VertexAttrib3D {
    glm::vec3 pos;//w要留下做透视除法和裁剪
    glm::vec2 uv;
    glm::vec4 color;
    glm::vec3 normal;
};
struct Mesh3D {
    std::vector<VertexAttrib3D> vertices;
    std::vector<glm::ivec3> indices;
};
struct Uniform3D:Uniform {
    glm::mat4 mvpMatrix;
    ColorBuffer* texture = nullptr;
    ~Uniform3D() override {
        delete texture;
    }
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
    ColorBuffer* texture = nullptr;
    ~UniformLight3D() override {
        delete texture;
    }
};
#endif //GAMEENGINE_RENDERCOMPONENTS_H
