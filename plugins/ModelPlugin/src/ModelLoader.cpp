#include "ModelLoader.h"

#include <cstdint>
#include <fstream>
#include <sstream>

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
