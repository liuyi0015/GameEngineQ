#include "ModelLoader.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <sstream>

#include "glm/common.hpp"
#include "glm/geometric.hpp"
#include "tiny_obj_c.h"

namespace {
    // 只读取纯 OBJ 几何数据（开启 triangulate 后每个 face 被三角化为 3 角点）。
    void appendShapeMesh(const tobj_mesh_f& mesh, const tobj_attrib_f& attrib, ModelSubmesh& target) {
        if (mesh.indices == nullptr || mesh.num_indices == 0) {
            return;
        }
        const size_t vertexCount = attrib.vertices.count / 3;
        const size_t normalCount = attrib.normals.count / 3;
        const size_t uvCount = attrib.texcoords.count / 2;
        const float* positions = attrib.vertices.ptr;
        const float* normals = attrib.normals.ptr;
        const float* uvs = attrib.texcoords.ptr;

        size_t cornerOffset = 0;
        const size_t faceCount = mesh.num_face_vertices != nullptr ? mesh.num_faces : 0;

        // 优先按逐 face 记录（triangulate=true 时每个 face 角点数为 3）处理，异常角数自动跳过保护。
        if (faceCount > 0) {
            for (size_t f = 0; f < faceCount; ++f) {
                const size_t corners = mesh.num_face_vertices[f];
                if (corners != 3 || cornerOffset + 3 > mesh.num_indices) {
                    cornerOffset += corners;
                    continue;
                }
                bool valid = true;
                ModelVertex triVerts[3];
                for (int k = 0; k < 3; ++k) {
                    const tobj_index idx = mesh.indices[cornerOffset + k];
                    if (idx.vertex_index < 0 || static_cast<size_t>(idx.vertex_index) >= vertexCount ||
                        positions == nullptr) {
                        valid = false;
                        break;
                    }
                    ModelVertex v;
                    const size_t vi = static_cast<size_t>(idx.vertex_index);
                    v.position = {positions[vi * 3 + 0], positions[vi * 3 + 1], positions[vi * 3 + 2]};
                    if (normals != nullptr && idx.normal_index >= 0 &&
                        static_cast<size_t>(idx.normal_index) < normalCount) {
                        const size_t ni = static_cast<size_t>(idx.normal_index);
                        v.normal = {normals[ni * 3 + 0], normals[ni * 3 + 1], normals[ni * 3 + 2]};
                    }
                    if (uvs != nullptr && idx.texcoord_index >= 0 &&
                        static_cast<size_t>(idx.texcoord_index) < uvCount) {
                        const size_t ti = static_cast<size_t>(idx.texcoord_index);
                        v.uv = {uvs[ti * 2 + 0], uvs[ti * 2 + 1]};
                    }
                    triVerts[k] = v;
                }
                cornerOffset += corners;
                if (!valid) {
                    continue;
                }
                const uint32_t base = static_cast<uint32_t>(target.vertices.size());
                target.vertices.push_back(triVerts[0]);
                target.vertices.push_back(triVerts[1]);
                target.vertices.push_back(triVerts[2]);
                target.triangles.emplace_back(base, base + 1, base + 2);
                target.faceMaterialIds.push_back(mesh.material_ids != nullptr ? mesh.material_ids[f] : -1);
            }
            return;
        }

        // 兜底：无 num_face_vertices 信息时直接按顺序每 3 个角点一组
        for (size_t i = 0; i + 3 <= mesh.num_indices; i += 3) {
            const uint32_t base = static_cast<uint32_t>(target.vertices.size());
            bool ok = true;
            for (int k = 0; k < 3; ++k) {
                const tobj_index idx = mesh.indices[i + k];
                if (idx.vertex_index < 0 || static_cast<size_t>(idx.vertex_index) >= vertexCount ||
                    positions == nullptr) {
                    ok = false;
                    break;
                }
                ModelVertex v;
                const size_t vi = static_cast<size_t>(idx.vertex_index);
                v.position = {positions[vi * 3 + 0], positions[vi * 3 + 1], positions[vi * 3 + 2]};
                if (uvs != nullptr && idx.texcoord_index >= 0 &&
                    static_cast<size_t>(idx.texcoord_index) < uvCount) {
                    const size_t ti = static_cast<size_t>(idx.texcoord_index);
                    v.uv = {uvs[ti * 2 + 0], uvs[ti * 2 + 1]};
                }
                target.vertices.push_back(v);
            }
            if (ok) {
                target.triangles.emplace_back(base, base + 1, base + 2);
                target.faceMaterialIds.push_back(-1);
            } else {
                target.vertices.resize(base);
            }
        }
    }
}

bool loadObjModel(const std::string& path, ModelData& out, std::string* errorMessage) {
    out = ModelData{};

    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        if (errorMessage) *errorMessage = "无法打开 OBJ 文件: " + path;
        return false;
    }
    const std::streamsize fileSize = file.tellg();
    if (fileSize <= 0) {
        if (errorMessage) *errorMessage = "OBJ 文件为空: " + path;
        return false;
    }
    file.seekg(0, std::ios::beg);
    std::vector<uint8_t> bytes(static_cast<size_t>(fileSize));
    if (!file.read(reinterpret_cast<char*>(bytes.data()), fileSize)) {
        if (errorMessage) *errorMessage = "读取 OBJ 文件失败: " + path;
        return false;
    }

    tobj_scene_f scene{};
    tobj_load_config cfg = tobj_default_config();
    cfg.triangulate = true;
    tobj_diag diag{};

    const tobj_result rc = tobj_load_obj_from_memory(&scene, bytes.data(), bytes.size(), &cfg, &diag);
    const tobj_allocator alloc = tobj_default_allocator();

    if (rc != TOBJ_OK) {
        if (errorMessage) {
            std::string msg = std::string("OBJ 解析失败: ") + tobj_result_string(rc);
            if (diag.err != nullptr && diag.err_len > 0) {
                msg.append(" | ");
                msg.append(diag.err, diag.err_len);
            }
            *errorMessage = msg;
        }
        tobj_diag_free(&diag, &alloc);
        tobj_scene_free(&scene);
        return false;
    }

    out.submeshes.reserve(scene.num_shapes);
    for (size_t i = 0; i < scene.num_shapes; ++i) {
        const tobj_shape_f& shape = scene.shapes[i];
        ModelSubmesh submesh;
        submesh.name = shape.name != nullptr ? shape.name : "";
        appendShapeMesh(shape.mesh, scene.attrib, submesh);
        if (!submesh.triangles.empty()) {
            out.submeshes.push_back(std::move(submesh));
        }
    }

    tobj_diag_free(&diag, &alloc);
    tobj_scene_free(&scene);

    if (out.submeshes.empty()) {
        if (errorMessage) *errorMessage = "OBJ 文件中未解析出有效的三角面网格: " + path;
        return false;
    }
    return true;
}

namespace {
    // 把接缝另一侧的 u 拉回与 u0 相差不超过 0.5 的相邻圈，配合 REPEAT 采样实现跨接缝连续采样。
    float unwrapU(float u, float u0) {
        while (u - u0 > 0.5f) u -= 1.0f;
        while (u - u0 < -0.5f) u += 1.0f;
        return u;
    }

    void fixTriangleSeams(ModelSubmesh& submesh) {
        auto& verts = submesh.vertices;
        for (const auto& tri : submesh.triangles) {
            const auto i0 = static_cast<size_t>(tri.x);
            const auto i1 = static_cast<size_t>(tri.y);
            const auto i2 = static_cast<size_t>(tri.z);
            if (i0 >= verts.size() || i1 >= verts.size() || i2 >= verts.size()) continue;
            const float u0 = verts[i0].uv.x;
            verts[i1].uv.x = unwrapU(verts[i1].uv.x, u0);
            verts[i2].uv.x = unwrapU(verts[i2].uv.x, u0);
        }
    }
}

void generateSubmeshUVs(ModelSubmesh& submesh, ModelUVProjection projection) {
    if (submesh.vertices.empty()) return;

    glm::vec3 minP = submesh.vertices[0].position;
    glm::vec3 maxP = minP;
    for (const auto& v : submesh.vertices) {
        minP = glm::min(minP, v.position);
        maxP = glm::max(maxP, v.position);
    }
    const glm::vec3 center = (minP + maxP) * 0.5f;
    const glm::vec3 extent = glm::max(maxP - minP, glm::vec3(1e-6f));
    constexpr float kPi = 3.14159265358979323846f;

    for (auto& v : submesh.vertices) {
        const glm::vec3 p = v.position - center;
        switch (projection) {
            case ModelUVProjection::Cylindrical: {
                const float angle = std::atan2(p.z, p.x); // [-pi, pi]
                float u = angle / (2.0f * kPi) + 0.5f;     // [0, 1]
                u -= std::floor(u);
                const float t = (v.position.y - minP.y) / extent.y;
                v.uv = {u, 1.0f - t};                      // v=0 在模型顶部
                break;
            }
            case ModelUVProjection::Spherical: {
                const float r = std::max(glm::length(p), 1e-6f);
                const float ny = std::clamp(p.y / r, -1.0f, 1.0f);
                const float angle = std::atan2(p.z, p.x);
                float u = angle / (2.0f * kPi) + 0.5f;
                u -= std::floor(u);
                const float t = 0.5f + std::asin(ny) / kPi; // 北极=1，南极=0
                v.uv = {u, 1.0f - t};                       // v=0 在北极
                break;
            }
            case ModelUVProjection::PlanarXZ: {
                const float u = (v.position.x - minP.x) / extent.x;
                const float w = (v.position.z - minP.z) / extent.z;
                v.uv = {u, w};
                break;
            }
        }
    }

    if (projection != ModelUVProjection::PlanarXZ) {
        fixTriangleSeams(submesh);
    }
}

size_t ensureModelUVs(ModelData& model, ModelUVProjection projection) {
    size_t patched = 0;
    for (auto& submesh : model.submeshes) {
        if (submesh.vertices.empty()) continue;
        const bool allZeroUV = std::all_of(submesh.vertices.begin(), submesh.vertices.end(),
            [](const ModelVertex& v) { return std::abs(v.uv.x) < 1e-6f && std::abs(v.uv.y) < 1e-6f; });
        if (allZeroUV) {
            generateSubmeshUVs(submesh, projection);
            ++patched;
        }
    }
    return patched;
}
