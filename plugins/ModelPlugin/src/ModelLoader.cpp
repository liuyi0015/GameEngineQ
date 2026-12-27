#include "ModelLoader.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <vector>

#include "glm/common.hpp"
#include "glm/geometric.hpp"
#include "tiny_obj_c.h"

namespace {
    std::string normalizeSlashes(std::string s) {
        std::replace(s.begin(), s.end(), '\\', '/');
        return s;
    }

    std::string resolveRelativePath(const std::filesystem::path& baseDir, const char* relName) {
        if (relName == nullptr || relName[0] == '\0') return "";
        std::string rel = normalizeSlashes(relName);
        std::filesystem::path p(rel);
        if (p.is_relative()) p = baseDir / p;
        return p.lexically_normal().generic_string();
    }

    ModelMaterial toModelMaterial(const tobj_material_f& m, const std::filesystem::path& texBaseDir) {
        ModelMaterial out;
        out.name = m.name != nullptr ? m.name : "";
        out.ambient = {m.ambient[0], m.ambient[1], m.ambient[2]};
        out.diffuse = {m.diffuse[0], m.diffuse[1], m.diffuse[2]};
        out.specular = {m.specular[0], m.specular[1], m.specular[2]};
        out.emission = {m.emission[0], m.emission[1], m.emission[2]};
        out.shininess = static_cast<float>(m.shininess);
        out.dissolve = static_cast<float>(m.dissolve);
        out.diffuseTexName = m.diffuse_texname != nullptr ? m.diffuse_texname : "";
        out.diffuseTexPath = resolveRelativePath(texBaseDir, m.diffuse_texname);
        out.bumpTexName = m.bump_texname != nullptr ? m.bump_texname : "";
        return out;
    }

    void freeMtlSourceBytes(void*, const uint8_t* data, size_t) {
        std::free(const_cast<uint8_t*>(data));
    }

    struct MtlResolverContext {
        std::filesystem::path objDir;
    };

    // tinyobj mtl_resolver：把 OBJ 中的 mtllib 名解析到 OBJ 所在目录下的文件字节，由 release 回调释放。
    tobj_result resolveMtlFromObjDir(void* ud, const char* mtllibName, tobj_mtl_source* out) {
        if (ud == nullptr || mtllibName == nullptr || out == nullptr) return TOBJ_ERR_INVALID_ARG;
        out->data = nullptr; out->len = 0; out->release = nullptr; out->release_ud = nullptr;
        const auto* ctx = static_cast<const MtlResolverContext*>(ud);
        const std::string rel = normalizeSlashes(mtllibName);
        const std::filesystem::path full = ctx->objDir / std::filesystem::path(rel);
        std::ifstream file(full, std::ios::binary | std::ios::ate);
        if (!file.is_open()) return TOBJ_ERR_NOT_FOUND; // tinyobj 将缺失 MTL 视为警告而非致命错误
        const std::streamsize n = file.tellg();
        if (n < 0) return TOBJ_ERR_IO;
        void* raw = std::malloc(static_cast<size_t>(n) > 0 ? static_cast<size_t>(n) : 1);
        if (raw == nullptr) return TOBJ_ERR_ALLOC;
        file.seekg(0, std::ios::beg);
        if (n > 0 && !file.read(static_cast<char*>(raw), n)) {
            std::free(raw);
            return TOBJ_ERR_IO;
        }
        out->data = static_cast<const uint8_t*>(raw);
        out->len = static_cast<size_t>(n);
        out->release = freeMtlSourceBytes;
        out->release_ud = nullptr;
        return TOBJ_OK;
    }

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
    MtlResolverContext mtlCtx{std::filesystem::absolute(std::filesystem::path(path)).parent_path()};
    cfg.mtl_resolver = resolveMtlFromObjDir;
    cfg.mtl_resolver_user_data = &mtlCtx;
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

    out.materials.reserve(scene.num_materials);
    for (size_t i = 0; i < scene.num_materials; ++i) {
        out.materials.push_back(toModelMaterial(scene.materials[i], mtlCtx.objDir));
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

bool loadMtlFile(const std::string& mtlPath, std::vector<ModelMaterial>& out, std::string* errorMessage) {
    out.clear();
    std::ifstream file(mtlPath, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        if (errorMessage) *errorMessage = "无法打开 MTL 文件: " + mtlPath;
        return false;
    }
    const std::streamsize n = file.tellg();
    if (n <= 0) {
        if (errorMessage) *errorMessage = "MTL 文件为空: " + mtlPath;
        return false;
    }
    std::vector<uint8_t> bytes(static_cast<size_t>(n));
    file.seekg(0, std::ios::beg);
    if (!file.read(reinterpret_cast<char*>(bytes.data()), n)) {
        if (errorMessage) *errorMessage = "读取 MTL 文件失败: " + mtlPath;
        return false;
    }

    tobj_material_list_f list{};
    tobj_load_config cfg = tobj_default_config();
    tobj_diag diag{};
    const tobj_result rc = tobj_parse_mtl_from_memory(&list, bytes.data(), bytes.size(), &cfg, &diag);
    const tobj_allocator alloc = tobj_default_allocator();
    if (rc != TOBJ_OK) {
        if (errorMessage) *errorMessage = std::string("MTL 解析失败: ") + tobj_result_string(rc);
        tobj_material_list_free(&list);
        tobj_diag_free(&diag, &alloc);
        return false;
    }
    const std::filesystem::path mtlDir = std::filesystem::absolute(std::filesystem::path(mtlPath)).parent_path();
    out.reserve(list.count);
    for (size_t i = 0; i < list.count; ++i) {
        out.push_back(toModelMaterial(list.items[i], mtlDir));
    }
    tobj_material_list_free(&list);
    tobj_diag_free(&diag, &alloc);
    return true;
}

std::vector<ModelSubmesh> splitModelByMaterial(const ModelData& model) {
    std::map<int, ModelSubmesh> buckets;
    for (const auto& sub : model.submeshes) {
        for (size_t t = 0; t < sub.triangles.size(); ++t) {
            const int matId = t < sub.faceMaterialIds.size() ? sub.faceMaterialIds[t] : -1;
            auto& dst = buckets[matId];
            const glm::uvec3 tri = sub.triangles[t];
            const auto i0 = static_cast<size_t>(tri.x);
            const auto i1 = static_cast<size_t>(tri.y);
            const auto i2 = static_cast<size_t>(tri.z);
            if (i0 >= sub.vertices.size() || i1 >= sub.vertices.size() || i2 >= sub.vertices.size()) continue;
            const uint32_t base = static_cast<uint32_t>(dst.vertices.size());
            dst.vertices.push_back(sub.vertices[i0]);
            dst.vertices.push_back(sub.vertices[i1]);
            dst.vertices.push_back(sub.vertices[i2]);
            dst.triangles.emplace_back(base, base + 1, base + 2);
            dst.faceMaterialIds.push_back(matId);
        }
    }
    std::vector<ModelSubmesh> out;
    out.reserve(buckets.size());
    for (auto& [matId, sub] : buckets) {
        sub.materialId = matId;
        sub.name = "material_" + std::to_string(matId);
        out.push_back(std::move(sub));
    }
    return out;
}
