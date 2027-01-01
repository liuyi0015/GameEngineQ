#include "MeshAsset.h"

#include <algorithm>
#include <cmath>

#include "MeshBuilder.h"

namespace {
    using gamejson::Value;

    Value vec3(const glm::vec3& v) {
        Value a = Value::ofArray();
        a.push(Value::ofNum(v.x)); a.push(Value::ofNum(v.y)); a.push(Value::ofNum(v.z));
        return a;
    }
    Value vec4(const glm::vec4& v) {
        Value a = Value::ofArray();
        a.push(Value::ofNum(v.r)); a.push(Value::ofNum(v.g)); a.push(Value::ofNum(v.b)); a.push(Value::ofNum(v.a));
        return a;
    }
    glm::vec3 getVec3(const Value& v, glm::vec3 fallback = glm::vec3(0.0f)) {
        if (!v.isArray() || v.arr.size() != 3) return fallback;
        return {static_cast<float>(v.arr[0].asNumber()), static_cast<float>(v.arr[1].asNumber()), static_cast<float>(v.arr[2].asNumber())};
    }
    glm::vec4 getVec4(const Value& v, glm::vec4 fallback = glm::vec4(1.0f)) {
        if (!v.isArray() || v.arr.size() != 4) return fallback;
        return {static_cast<float>(v.arr[0].asNumber()), static_cast<float>(v.arr[1].asNumber()), static_cast<float>(v.arr[2].asNumber()), static_cast<float>(v.arr[3].asNumber())};
    }
    const char* typeName(MeshPrimitiveType t) {
        switch (t) {
            case MeshPrimitiveType::Box: return "box";
            case MeshPrimitiveType::RotatedBox: return "rotatedBox";
            case MeshPrimitiveType::Quad: return "quad";
            case MeshPrimitiveType::Tri: return "tri";
            case MeshPrimitiveType::Cylinder: return "cylinder";
        }
        return "box";
    }
    glm::vec3 rotateY(const glm::vec3& p, float degrees) {
        const float a = degrees * 3.14159265358979323846f / 180.0f;
        const float c = std::cos(a), s = std::sin(a);
        return {p.x * c + p.z * s, p.y, -p.x * s + p.z * c};
    }
    void applyWorldBoxUV(MeshBuilder& mb, size_t start, float uTileMeters, float vTileMeters) {
        if (start >= mb.vertices.size()) return;
        glm::vec3 lo = mb.vertices[start].pos, hi = lo;
        for (size_t i = start + 1; i < mb.vertices.size(); ++i) {
            const glm::vec3& p = mb.vertices[i].pos;
            lo.x = std::min(lo.x, p.x); lo.y = std::min(lo.y, p.y); lo.z = std::min(lo.z, p.z);
            hi.x = std::max(hi.x, p.x); hi.y = std::max(hi.y, p.y); hi.z = std::max(hi.z, p.z);
        }
        const float dx = std::max(hi.x - lo.x, 1e-6f), dy = std::max(hi.y - lo.y, 1e-6f), dz = std::max(hi.z - lo.z, 1e-6f);
        const float sideU = uTileMeters > 0.0f ? 1.0f / uTileMeters : 1.0f;
        const float sideV = vTileMeters > 0.0f ? 1.0f / vTileMeters : 1.0f;
        for (size_t i = start; i < mb.vertices.size(); ++i) {
            Vertex3D& v = mb.vertices[i]; const glm::vec3& p = v.pos; const glm::vec3& n = v.normal;
            if (std::fabs(n.y) > 0.9f) {
                v.uv.x = uTileMeters > 0.0f ? (p.x - lo.x) / uTileMeters : (p.x - lo.x) / dx;
                const float z = n.y > 0.0f ? p.z - lo.z : hi.z - p.z;
                v.uv.y = uTileMeters > 0.0f ? z / uTileMeters : z / dz;
            } else {
                if (std::fabs(n.x) > std::fabs(n.z)) {
                    const float x = n.x > 0.0f ? hi.z - p.z : p.z - lo.z;
                    v.uv.x = x * sideU;
                } else {
                    const float x = n.z > 0.0f ? p.x - lo.x : hi.x - p.x;
                    v.uv.x = x * sideU;
                }
                v.uv.y = vTileMeters > 0.0f ? (hi.y - p.y) / vTileMeters : (hi.y - p.y) * sideV;
            }
        }
    }
}

gamejson::Value meshRecipeToJson(const MeshRecipe& recipe) {
    Value out = Value::ofArray();
    for (const auto& p : recipe) {
        Value j = Value::ofObject();
        j.set("shape", Value::ofStr(typeName(p.type)));
        j.set("color", vec4(p.color));
        j.set("worldUV", Value::ofBool(p.worldUV));
        switch (p.type) {
            case MeshPrimitiveType::Box:
            case MeshPrimitiveType::RotatedBox:
                j.set("center", vec3(p.center)); j.set("size", vec3(p.size));
                j.set("yaw", Value::ofNum(p.yawDeg)); j.set("u", Value::ofNum(p.uTileMeters));
                j.set("v", Value::ofNum(p.vTileMeters)); j.set("faceMask", Value::ofInt(p.faceMask));
                break;
            case MeshPrimitiveType::Quad:
            case MeshPrimitiveType::Tri: {
                Value points = Value::ofArray();
                const int count = p.type == MeshPrimitiveType::Quad ? 4 : 3;
                for (int i = 0; i < count; ++i) points.push(vec3(p.points[static_cast<size_t>(i)]));
                j.set("points", std::move(points)); j.set("normal", vec3(p.normal));
                if (p.type == MeshPrimitiveType::Quad) {
                    j.set("u", Value::ofNum(p.uTileMeters)); j.set("v", Value::ofNum(p.vTileMeters));
                }
                break;
            }
            case MeshPrimitiveType::Cylinder:
                j.set("base", vec3(p.baseCenter)); j.set("rBottom", Value::ofNum(p.rBottom));
                j.set("rTop", Value::ofNum(p.rTop)); j.set("height", Value::ofNum(p.height));
                j.set("segments", Value::ofInt(p.segments)); j.set("capTop", Value::ofBool(p.capTop));
                j.set("yaw", Value::ofNum(p.yawDeg));
                break;
        }
        out.push(std::move(j));
    }
    return out;
}

bool meshRecipeFromJson(const gamejson::Value& value, MeshRecipe& out, std::string& error) {
    if (!value.isArray()) { error = "mesh recipe 必须是数组"; return false; }
    out.clear(); out.reserve(value.arr.size());
    for (size_t i = 0; i < value.arr.size(); ++i) {
        const Value& j = value.arr[i];
        if (!j.isObject()) { error = "mesh primitive 不是对象，索引 " + std::to_string(i); return false; }
        MeshPrimitive p;
        const std::string shape = j.get("shape").asString();
        if (shape == "box") p.type = MeshPrimitiveType::Box;
        else if (shape == "rotatedBox") p.type = MeshPrimitiveType::RotatedBox;
        else if (shape == "quad") p.type = MeshPrimitiveType::Quad;
        else if (shape == "tri") p.type = MeshPrimitiveType::Tri;
        else if (shape == "cylinder") p.type = MeshPrimitiveType::Cylinder;
        else { error = "未知 mesh shape: " + shape; return false; }
        p.color = getVec4(j.get("color"));
        p.worldUV = j.get("worldUV").asBool(false);
        p.yawDeg = static_cast<float>(j.get("yaw").asNumber());
        p.uTileMeters = static_cast<float>(j.get("u").asNumber());
        p.vTileMeters = static_cast<float>(j.get("v").asNumber());
        p.faceMask = j.get("faceMask").asInt(63);
        if (p.type == MeshPrimitiveType::Box || p.type == MeshPrimitiveType::RotatedBox) {
            p.center = getVec3(j.get("center")); p.size = getVec3(j.get("size"), glm::vec3(1.0f));
            if (p.size.x <= 0 || p.size.y <= 0 || p.size.z <= 0) { error = "box size 非正数"; return false; }
        } else if (p.type == MeshPrimitiveType::Quad || p.type == MeshPrimitiveType::Tri) {
            const Value& points = j.get("points");
            const size_t expected = p.type == MeshPrimitiveType::Quad ? 4u : 3u;
            if (!points.isArray() || points.arr.size() != expected) { error = "quad/tri points 数量错误"; return false; }
            for (size_t k = 0; k < expected; ++k) p.points[k] = getVec3(points.arr[k]);
            p.normal = getVec3(j.get("normal"), glm::vec3(0, 1, 0));
        } else {
            p.baseCenter = getVec3(j.get("base"));
            p.rBottom = static_cast<float>(j.get("rBottom").asNumber());
            p.rTop = static_cast<float>(j.get("rTop").asNumber());
            p.height = static_cast<float>(j.get("height").asNumber());
            p.segments = j.get("segments").asInt(); p.capTop = j.get("capTop").asBool(true);
            if (p.height <= 0 || p.segments < 3) { error = "cylinder 参数无效"; return false; }
        }
        out.push_back(p);
    }
    return true;
}

gamejson::Value meshRecipeSetToJson(const MeshRecipeSet& set) {
    Value j = Value::ofObject();
    j.set("road", meshRecipeToJson(set.road)); j.set("walk", meshRecipeToJson(set.walk));
    j.set("solid", meshRecipeToJson(set.solid)); j.set("emissive", meshRecipeToJson(set.emissive));
    return j;
}

bool meshRecipeSetFromJson(const gamejson::Value& value, MeshRecipeSet& out, std::string& error) {
    return meshRecipeFromJson(value.get("road"), out.road, error) &&
           meshRecipeFromJson(value.get("walk"), out.walk, error) &&
           meshRecipeFromJson(value.get("solid"), out.solid, error) &&
           meshRecipeFromJson(value.get("emissive"), out.emissive, error);
}

void appendMeshRecipe(MeshBuilder& dst, const MeshRecipe& recipe, const glm::vec3& offset, float yawDeg) {
    MeshRecipe* savedRecorder = dst.recordRecipe;
    dst.recordRecipe = nullptr; // 实例化不是再次导出，避免把同一零件重复写入目标 recipe
    for (const auto& p : recipe) {
        switch (p.type) {
            case MeshPrimitiveType::Box:
            case MeshPrimitiveType::RotatedBox: {
                const size_t vertexStart = dst.vertices.size();
                const glm::vec3 c = rotateY(p.center, yawDeg) + offset;
                const float yaw = p.yawDeg + yawDeg;
                if (p.type == MeshPrimitiveType::Box && std::fabs(yawDeg) < 1e-5f)
                    dst.addBox(c, p.size, p.color, p.uTileMeters, p.vTileMeters, p.faceMask);
                else
                    dst.addRotatedBox(c, yaw, p.size, p.color, p.faceMask, p.uTileMeters, p.vTileMeters);
                if (p.worldUV) applyWorldBoxUV(dst, vertexStart, p.uTileMeters, p.vTileMeters);
                break;
            }
            case MeshPrimitiveType::Quad:
                dst.addQuad(rotateY(p.points[0], yawDeg) + offset, rotateY(p.points[1], yawDeg) + offset,
                            rotateY(p.points[2], yawDeg) + offset, rotateY(p.points[3], yawDeg) + offset,
                            rotateY(p.normal, yawDeg), p.color, p.uTileMeters, p.vTileMeters);
                break;
            case MeshPrimitiveType::Tri: {
                const size_t vertexStart = dst.vertices.size();
                dst.addTri(rotateY(p.points[0], yawDeg) + offset, rotateY(p.points[1], yawDeg) + offset,
                           rotateY(p.points[2], yawDeg) + offset, rotateY(p.normal, yawDeg), p.color);
                if (p.worldUV) {
                    for (size_t i = vertexStart; i < dst.vertices.size(); ++i) {
                        const glm::vec3& pos = dst.vertices[i].pos;
                        dst.vertices[i].uv = {pos.x * 0.2f, pos.z * 0.2f};
                    }
                }
                break;
            }
            case MeshPrimitiveType::Cylinder:
                dst.addCylinder(rotateY(p.baseCenter, yawDeg) + offset, p.rBottom, p.rTop, p.height,
                                p.segments, p.color, p.capTop, p.yawDeg + yawDeg);
                break;
        }
    }
    dst.recordRecipe = savedRecorder;
}

TownStaticMeshes bakeMeshRecipeSet(const MeshRecipeSet& set) {
    MeshBuilder road, walk, solid, emissive;
    appendMeshRecipe(road, set.road); appendMeshRecipe(walk, set.walk);
    appendMeshRecipe(solid, set.solid); appendMeshRecipe(emissive, set.emissive);
    TownStaticMeshes out;
    out.road = road.toPackedMesh(); out.walk = walk.toPackedMesh();
    out.solid = solid.toPackedMesh(); out.emissive = emissive.toPackedMesh();
    return out;
}
