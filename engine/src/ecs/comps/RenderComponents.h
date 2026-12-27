//
// Created by XL0002 on 2026/10/12.
//

#ifndef GAMEENGINEQ_RENDERCOMPONENTS_H
#define GAMEENGINEQ_RENDERCOMPONENTS_H
#include "glm/vec3.hpp"
#include "glm/vec2.hpp"
#include "glm/vec4.hpp"
#include <string>
#include <vector>
#include <SDL3/SDL_pixels.h>
#include <SDL3/SDL_surface.h>
#include <any>
struct Mesh {
    std::vector<std::any> vertices;
    std::vector<glm::ivec3> indices;
};
struct Material {
    //每个物体在不同pass用到的着色器等参数不同
    std::unordered_map<std::string,std::any> passRecipeMap;
};
//绘制声明，和资源声明互不干扰
struct Drawable2DFlag {
    int z_order = 0;
    Material material;
    Mesh mesh;
};
struct Drawable3DFlag {
    Material material;
    Mesh mesh;
};

struct Camera2DComp {
    float captureWidth;
    float captureHeight;
    std::string targetName;
};
struct Camera3DComp {
    //垂直视场角
    float fov;
    //视锥宽高比
    float a;
    float nearZ;
    float farZ;
    std::string targetName;
    // 3D 场景清屏背景色（RGBA 0..1），默认保持引擎旧值；放在末尾保持既有 5 字段聚合初始化兼容
    glm::vec4 clearColor{0.16f, 0.18f, 0.22f, 1.0f};
};

// 2D 材质贴图配方（纯数据结构：GPU Render2DPass、TextLabelSystem 与软渲染插件共用读取；不包含任何软渲染器类）
struct SoftRecipe {
    std::string pipeline_name;
    SDL_Color color;
    SDL_Surface* surface;
};

// 2D 顶点数据（纯数据结构：Upload2DPass / Render2DPass / 软渲染插件共用）
struct VertexAttrib2D {
    glm::vec2 pos;          // 局部坐标
    glm::vec2 uv;
    glm::vec4 color{1.0f};  // 默认白色顶点色
};

#endif //GAMEENGINEQ_RENDERCOMPONENTS_H
