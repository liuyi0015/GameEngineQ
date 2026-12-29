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
#include <cstdint>
#include <cstring>
#include <type_traits>
struct Mesh {
    std::vector<std::any> vertices;
    std::vector<glm::ivec3> indices;
    // 可选紧凑顶点流：非空时 GPU Upload3DPass 直接整块 memcpy 上传，免逐顶点 std::any 堆分配。
    // 适合十万~百万级程序化静态网格（Debug CRT 下逐顶点 any 堆分配会慢到秒级甚至触发窗口假死）。
    // 仅支持平凡可复制顶点类型（Vertex3D 48B / ColorVertex3D 28B）；使用 packed 通道后不要再依赖 vertices 非空。
    std::vector<uint8_t> packedVertices;
    uint32_t packedStride = 0;
    // 动态网格内容版本：内容变化时由生产者显式递增；静态网格保持 0 即可。
    uint64_t revision = 0;
    uint64_t indexRevision = 0;

    template <typename T>
    void setPackedVertices(const std::vector<T>& src) {
        static_assert(std::is_trivially_copyable_v<T>, "packed vertices must be trivially copyable");
        packedStride = static_cast<uint32_t>(sizeof(T));
        packedVertices.resize(src.size() * sizeof(T));
        if (!packedVertices.empty()) std::memcpy(packedVertices.data(), src.data(), packedVertices.size());
    }
    [[nodiscard]] bool hasPackedVertices() const { return !packedVertices.empty() && packedStride != 0; }
    [[nodiscard]] size_t vertexCount() const {
        return hasPackedVertices() ? (packedVertices.size() / packedStride) : vertices.size();
    }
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
