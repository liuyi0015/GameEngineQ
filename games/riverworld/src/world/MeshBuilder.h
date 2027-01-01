#pragma once

#include <vector>

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "ecs/comps/RenderComponents.h"
#include "ecs/systems/render-chain/Upload3DPass.h"

// 山河工程静态网格合批器；只保留地形、植被与村落实际使用的图元。
struct MeshBuilder {
    std::vector<Vertex3D> vertices;
    std::vector<glm::ivec3> indices;

    void addBox(const glm::vec3& center, const glm::vec3& size, const glm::vec4& color,
                float uTileMeters = 0.0f, float vTileMeters = 0.0f, int faceMask = 63);
    void addQuad(const glm::vec3& tl, const glm::vec3& tr, const glm::vec3& br, const glm::vec3& bl,
                 const glm::vec3& normal, const glm::vec4& color, float uRepeat = 1.0f, float vRepeat = 1.0f);
    void addTri(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c,
                const glm::vec3& normal, const glm::vec4& color);
    void addCylinder(const glm::vec3& baseCenter, float rBottom, float rTop, float height,
                     int segments, const glm::vec4& color, bool capTop = true);

    Mesh toPackedMesh() const;
};
