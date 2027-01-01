#include "MeshBuilder.h"

#include <algorithm>
#include <cmath>

#include <glm/geometric.hpp>

namespace {
    glm::vec3 rotY(const glm::vec3& p, float rad) {
        const float c = std::cos(rad), s = std::sin(rad);
        return {p.x * c + p.z * s, p.y, -p.x * s + p.z * c};
    }
}

void MeshBuilder::addQuad(const glm::vec3& tl, const glm::vec3& tr, const glm::vec3& br, const glm::vec3& bl,
                          const glm::vec3& normal, const glm::vec4& color, float uRepeat, float vRepeat) {
    const int base = static_cast<int>(vertices.size());
    const glm::vec2 uvs[4] = {{0.0f, 0.0f}, {uRepeat, 0.0f}, {uRepeat, vRepeat}, {0.0f, vRepeat}};
    const glm::vec3 ps[4] = {tl, tr, br, bl};
    for (int k = 0; k < 4; ++k) {
        Vertex3D v{};
        v.pos = ps[k];
        v.normal = normal;
        v.color = color;
        v.uv = uvs[k];
        vertices.push_back(v);
    }
    indices.emplace_back(base, base + 1, base + 2);
    indices.emplace_back(base, base + 2, base + 3);
    if (recordRecipe != nullptr && recipeNesting == 0) {
        MeshPrimitive p;
        p.type = MeshPrimitiveType::Quad;
        p.points = {tl, tr, br, bl};
        p.normal = normal;
        p.color = color;
        p.uTileMeters = uRepeat;
        p.vTileMeters = vRepeat;
        recordRecipe->push_back(p);
    }
}

void MeshBuilder::addTri(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c,
                         const glm::vec3& normal, const glm::vec4& color) {
    const int base = static_cast<int>(vertices.size());
    const glm::vec3 ps[3] = {a, b, c};
    for (int k = 0; k < 3; ++k) {
        Vertex3D v{};
        v.pos = ps[k];
        v.normal = normal;
        v.color = color;
        v.uv = glm::vec2(ps[k].x * 0.2f, ps[k].z * 0.2f);
        vertices.push_back(v);
    }
    indices.emplace_back(base, base + 1, base + 2);
    if (recordRecipe != nullptr && recipeNesting == 0) {
        MeshPrimitive p;
        p.type = MeshPrimitiveType::Tri;
        p.points[0] = a; p.points[1] = b; p.points[2] = c;
        p.normal = normal;
        p.color = color;
        recordRecipe->push_back(p);
    }
}

void MeshBuilder::addBox(const glm::vec3& center, const glm::vec3& size, const glm::vec4& color,
                         float uTileMeters, float vTileMeters, int faceMask) {
    const bool record = recordRecipe != nullptr && recipeNesting == 0;
    if (record) ++recipeNesting;
    const glm::vec3 h = size * 0.5f;
    const float minX = center.x - h.x, maxX = center.x + h.x;
    const float minY = center.y - h.y, maxY = center.y + h.y;
    const float minZ = center.z - h.z, maxZ = center.z + h.z;

    const float sideU = uTileMeters > 0.0f ? 1.0f / uTileMeters : 1.0f;
    const float sideV = vTileMeters > 0.0f ? 1.0f / vTileMeters : 1.0f;

    // +Z 面（宽 size.x，高 size.y）
    if (faceMask & 1) {
        addQuad({minX, maxY, maxZ}, {maxX, maxY, maxZ}, {maxX, minY, maxZ}, {minX, minY, maxZ},
                {0, 0, 1}, color, size.x * sideU, size.y * sideV);
    }
    // -Z 面
    if (faceMask & 2) {
        addQuad({maxX, maxY, minZ}, {minX, maxY, minZ}, {minX, minY, minZ}, {maxX, minY, minZ},
                {0, 0, -1}, color, size.x * sideU, size.y * sideV);
    }
    // +X 面（宽 size.z）
    if (faceMask & 4) {
        addQuad({maxX, maxY, maxZ}, {maxX, maxY, minZ}, {maxX, minY, minZ}, {maxX, minY, maxZ},
                {1, 0, 0}, color, size.z * sideU, size.y * sideV);
    }
    // -X 面
    if (faceMask & 8) {
        addQuad({minX, maxY, minZ}, {minX, maxY, maxZ}, {minX, minY, maxZ}, {minX, minY, minZ},
                {-1, 0, 0}, color, size.z * sideU, size.y * sideV);
    }
    // 顶面 +Y
    if (faceMask & 16) {
        addQuad({minX, maxY, minZ}, {maxX, maxY, minZ}, {maxX, maxY, maxZ}, {minX, maxY, maxZ},
                {0, 1, 0}, color,
                uTileMeters > 0.0f ? size.x / uTileMeters : 1.0f,
                uTileMeters > 0.0f ? size.z / uTileMeters : 1.0f);
    }
    // 底面 -Y
    if (faceMask & 32) {
        addQuad({minX, minY, maxZ}, {maxX, minY, maxZ}, {maxX, minY, minZ}, {minX, minY, minZ},
                {0, -1, 0}, color,
                uTileMeters > 0.0f ? size.x / uTileMeters : 1.0f,
                uTileMeters > 0.0f ? size.z / uTileMeters : 1.0f);
    }
    if (record) {
        --recipeNesting;
        MeshPrimitive p;
        p.type = MeshPrimitiveType::Box;
        p.center = center; p.size = size; p.color = color;
        p.uTileMeters = uTileMeters; p.vTileMeters = vTileMeters; p.faceMask = faceMask;
        recordRecipe->push_back(p);
    }
}

void MeshBuilder::addRotatedBox(const glm::vec3& center, float yawDeg, const glm::vec3& size,
                               const glm::vec4& color, int faceMask,
                               float uTileMeters, float vTileMeters) {
    // 直接复用轴对齐盒后变换到世界坐标（保持面法线同步旋转）
    const size_t vStart = vertices.size();
    MeshBuilder tmp;
    tmp.addBox({0, 0, 0}, size, color, uTileMeters, vTileMeters, faceMask);
    const float rad = yawDeg * 3.14159265358979323846f / 180.0f;
    for (const auto& v : tmp.vertices) {
        Vertex3D w = v;
        w.pos = rotY(v.pos, rad) + center;
        w.normal = rotY(v.normal, rad);
        vertices.push_back(w);
    }
    for (const auto& tri : tmp.indices) {
        indices.emplace_back(tri.x + static_cast<int>(vStart),
                             tri.y + static_cast<int>(vStart),
                             tri.z + static_cast<int>(vStart));
    }
    if (recordRecipe != nullptr && recipeNesting == 0) {
        MeshPrimitive p;
        p.type = MeshPrimitiveType::RotatedBox;
        p.center = center; p.yawDeg = yawDeg; p.size = size; p.color = color;
        p.faceMask = faceMask; p.uTileMeters = uTileMeters; p.vTileMeters = vTileMeters;
        recordRecipe->push_back(p);
    }
}

void MeshBuilder::addCylinder(const glm::vec3& baseCenter, float rBottom, float rTop, float height,
                              int segments, const glm::vec4& color, bool capTop, float yawDeg) {
    if (segments < 3 || height <= 0.0f) return;
    const bool record = recordRecipe != nullptr && recipeNesting == 0;
    if (record) ++recipeNesting;
    constexpr float kTwoPi = 6.28318530717958647692f;
    const float yaw = yawDeg * 3.14159265358979323846f / 180.0f;
    for (int s = 0; s < segments; ++s) {
        const float a0 = static_cast<float>(s) / segments * kTwoPi + yaw;
        const float a1 = static_cast<float>(s + 1) / segments * kTwoPi + yaw;
        const glm::vec3 b0(baseCenter.x + std::cos(a0) * rBottom, baseCenter.y, baseCenter.z + std::sin(a0) * rBottom);
        const glm::vec3 b1(baseCenter.x + std::cos(a1) * rBottom, baseCenter.y, baseCenter.z + std::sin(a1) * rBottom);
        const glm::vec3 t1(baseCenter.x + std::cos(a1) * rTop, baseCenter.y + height, baseCenter.z + std::sin(a1) * rTop);
        const glm::vec3 t0(baseCenter.x + std::cos(a0) * rTop, baseCenter.y + height, baseCenter.z + std::sin(a0) * rTop);
        const float am = (a0 + a1) * 0.5f;
        const glm::vec3 n = glm::normalize(glm::vec3(std::cos(am), (rBottom - rTop) / height * 0.5f, std::sin(am)));
        // 注意圆坐标 (cos a, sin a) 对应 (x, z)，a 增大时从 +X 向 +Z 转
        addQuad(t0, t1, b1, b0, n, color, 1.0f, 1.0f);

        if (capTop && rTop > 1e-4f) {
            const glm::vec3 topCenter(baseCenter.x, baseCenter.y + height, baseCenter.z);
            const int base = static_cast<int>(vertices.size());
            auto makeV = [](const glm::vec3& p, const glm::vec2& uv, const glm::vec4& c) {
                Vertex3D v{}; v.pos = p; v.normal = {0, 1, 0}; v.color = c; v.uv = uv; return v;
            };
            vertices.push_back(makeV(topCenter, {0.5f, 0.5f}, color));
            vertices.push_back(makeV(t0, {0, 0}, color));
            vertices.push_back(makeV(t1, {1, 0}, color));
            indices.emplace_back(base, base + 1, base + 2);
        }
    }
    if (record) {
        --recipeNesting;
        MeshPrimitive p;
        p.type = MeshPrimitiveType::Cylinder;
        p.baseCenter = baseCenter; p.rBottom = rBottom; p.rTop = rTop; p.height = height;
        p.segments = segments; p.color = color; p.capTop = capTop; p.yawDeg = yawDeg;
        recordRecipe->push_back(p);
    }
}

Mesh MeshBuilder::toMesh() const {
    Mesh m;
    m.vertices.reserve(vertices.size());
    for (const auto& v : vertices) m.vertices.emplace_back(v);
    m.indices = indices;
    return m;
}

Mesh MeshBuilder::toPackedMesh() const {
    Mesh m;
    m.setPackedVertices(vertices);
    m.indices = indices;
    return m;
}

void ColorMeshBuilder::addBox(const glm::vec3& center, const glm::vec3& size, const glm::vec4& color) {
    const glm::vec3 h = size * 0.5f;
    const float minX = center.x - h.x, maxX = center.x + h.x;
    const float minY = center.y - h.y, maxY = center.y + h.y;
    const float minZ = center.z - h.z, maxZ = center.z + h.z;
    auto quad = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d) {
        const int base = static_cast<int>(vertices.size());
        for (const glm::vec3& p : {a, b, c, d}) {
            ColorVertex3D v{};
            v.pos = p;
            v.color = color;
            vertices.push_back(v);
        }
        indices.emplace_back(base, base + 1, base + 2);
        indices.emplace_back(base, base + 2, base + 3);
    };
    quad({minX, maxY, maxZ}, {maxX, maxY, maxZ}, {maxX, minY, maxZ}, {minX, minY, maxZ});
    quad({maxX, maxY, minZ}, {minX, maxY, minZ}, {minX, minY, minZ}, {maxX, minY, minZ});
    quad({maxX, maxY, maxZ}, {maxX, maxY, minZ}, {maxX, minY, minZ}, {maxX, minY, maxZ});
    quad({minX, maxY, minZ}, {minX, maxY, maxZ}, {minX, minY, maxZ}, {minX, minY, minZ});
    quad({minX, maxY, minZ}, {maxX, maxY, minZ}, {maxX, maxY, maxZ}, {minX, maxY, maxZ});
}

Mesh ColorMeshBuilder::toMesh() const {
    Mesh m;
    m.vertices.reserve(vertices.size());
    for (const auto& v : vertices) m.vertices.emplace_back(v);
    m.indices = indices;
    return m;
}

void appendMesh(MeshBuilder& dst, const MeshBuilder& src, const glm::vec3& offset) {
    const int base = static_cast<int>(dst.vertices.size());
    for (auto v : src.vertices) {
        v.pos += offset;
        dst.vertices.push_back(v);
    }
    for (const auto& t : src.indices) {
        dst.indices.emplace_back(t.x + base, t.y + base, t.z + base);
    }
}
