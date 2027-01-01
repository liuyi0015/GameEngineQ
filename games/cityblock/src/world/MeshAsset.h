#pragma once

#include <array>
#include <string>
#include <vector>

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "core/Json.h"
#include "ecs/comps/RenderComponents.h"

struct MeshBuilder;

// 可序列化的网格零件。Prefab JSON 保存设计参数，不保存展开后的海量顶点。
enum class MeshPrimitiveType { Box = 0, RotatedBox, Quad, Tri, Cylinder };

struct MeshPrimitive {
    MeshPrimitiveType type = MeshPrimitiveType::Box;
    glm::vec3 center{0.0f};
    glm::vec3 size{1.0f};
    glm::vec4 color{1.0f};
    float yawDeg = 0.0f;
    float uTileMeters = 0.0f;
    float vTileMeters = 0.0f;
    int faceMask = 63;
    std::array<glm::vec3, 4> points{};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    glm::vec3 baseCenter{0.0f};
    float rBottom = 0.0f, rTop = 0.0f, height = 0.0f;
    int segments = 0;
    bool capTop = true;
    // 旧城市按世界轴对齐盒/世界 XZ 投影计算 UV；烘焙件保留该贴图约定。
    bool worldUV = false;
};

using MeshRecipe = std::vector<MeshPrimitive>;

struct MeshRecipeSet {
    MeshRecipe road;
    MeshRecipe walk;
    MeshRecipe solid;
    MeshRecipe emissive;
};

struct TownStaticMeshes {
    Mesh road;
    Mesh walk;
    Mesh solid;
    Mesh emissive;
};

gamejson::Value meshRecipeToJson(const MeshRecipe& recipe);
bool meshRecipeFromJson(const gamejson::Value& value, MeshRecipe& out, std::string& error);
gamejson::Value meshRecipeSetToJson(const MeshRecipeSet& set);
bool meshRecipeSetFromJson(const gamejson::Value& value, MeshRecipeSet& out, std::string& error);

// 以局部坐标实例化零件；offset 为楼中心/物体原点，yawDeg 遵循引擎 rotY 约定。
void appendMeshRecipe(MeshBuilder& dst, const MeshRecipe& recipe,
                      const glm::vec3& offset = glm::vec3(0.0f), float yawDeg = 0.0f);
TownStaticMeshes bakeMeshRecipeSet(const MeshRecipeSet& set);
