#pragma once

#include <vector>

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "ecs/comps/RenderComponents.h"
#include "ecs/systems/render-chain/Upload3DPass.h"
#include "MeshAsset.h"

// 顶点级网格累积器。离线城市导出器可同时记录零件 recipe，运行时只负责实例化资产。
// UV 约定：v=0 为图片顶部（顶边），与引擎 GPU 贴图左上原点一致；侧面 UV 按米数平铺（配合 REPEAT 采样器）。
struct MeshBuilder {
    std::vector<Vertex3D> vertices;
    std::vector<glm::ivec3> indices;
    MeshRecipe* recordRecipe = nullptr; // 非空时记录顶层零件；复合零件内部调用不会重复记录
    int recipeNesting = 0;

    // faceMask 位：1=+Z, 2=-Z, 4=+X, 8=-X, 16=顶(+Y), 32=底(-Y)，默认全画。
    void addBox(const glm::vec3& center, const glm::vec3& size, const glm::vec4& color,
                float uTileMeters = 0.0f, float vTileMeters = 0.0f, int faceMask = 63);
    void addRotatedBox(const glm::vec3& center, float yawDeg, const glm::vec3& size,
                       const glm::vec4& color, int faceMask = 63,
                       float uTileMeters = 0.0f, float vTileMeters = 0.0f);
    void addQuad(const glm::vec3& tl, const glm::vec3& tr, const glm::vec3& br, const glm::vec3& bl,
                 const glm::vec3& normal, const glm::vec4& color, float uRepeat = 1.0f, float vRepeat = 1.0f);
    // 单个三角形（双面条带法线由调用方给，外观屋顶/山墙斜面用）
    void addTri(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& normal, const glm::vec4& color);
    // 圆台/圆柱（segments 段，每侧面独立平面法线形成利落低多边形切面）
    void addCylinder(const glm::vec3& baseCenter, float rBottom, float rTop, float height,
                     int segments, const glm::vec4& color, bool capTop = true, float yawDeg = 0.0f);

    Mesh toMesh() const;
    Mesh toPackedMesh() const; // 紧凑二进制顶点输出，走 Upload3DPass 零逐顶点分配上传
};

// 28 字节 ColorVertex3D 累积器（用于 3d_fog / 3d_lambert 等无 UV 管线，如远景雾中天际线）
struct ColorMeshBuilder {
    std::vector<ColorVertex3D> vertices;
    std::vector<glm::ivec3> indices;

    void addBox(const glm::vec3& center, const glm::vec3& size, const glm::vec4& color);
    Mesh toMesh() const;
    Mesh toPackedMesh() const; // 紧凑二进制顶点输出，走 Upload3DPass 零逐顶点分配上传
};

// 工具：把多个静态子部件拼进单个网格
void appendMesh(MeshBuilder& dst, const MeshBuilder& src, const glm::vec3& offset);
