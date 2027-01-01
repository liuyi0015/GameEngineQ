#include "Prefab.h"
#include "InteriorAudit.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <stdexcept>

namespace city {
namespace {

    std::string readFileText(const std::string& path) {
        std::ifstream in(path, std::ios::binary);
        if (!in) throw std::runtime_error("预制体/场景 JSON 文件打不开: " + path);
        std::ostringstream ss;
        ss << in.rdbuf();
        return ss.str();
    }

    Vec3f parseVec3(const gamejson::Value& v, const char* fieldName, const std::string& where, Vec3f def = {}) {
        if (v.isNull()) return def;
        if (!v.isArray() || v.arr.size() < 3) {
            throw std::runtime_error(where + " 字段 " + fieldName + " 必须是 [x,y,z] 三元数组");
        }
        return Vec3f{static_cast<float>(v.arr[0].asNumber(def.x)),
                     static_cast<float>(v.arr[1].asNumber(def.y)),
                     static_cast<float>(v.arr[2].asNumber(def.z))};
    }

    // 颜色支持 [r,g,b(,a)]（<=1.0 按 0..1，否则按 0..255）或 "#RRGGBB" 字符串
    void parseColor(const gamejson::Value& v, float& r, float& g, float& b, float& a, bool defA = true) {
        a = defA ? 1.0f : a;
        if (v.isNull()) return;
        if (v.isArray() && v.arr.size() >= 3) {
            auto ch = [](double n) -> float {
                float f = static_cast<float>(n);
                return f > 1.5f ? f / 255.0f : f;
            };
            r = std::clamp(ch(v.arr[0].asNumber()), 0.0f, 1.0f);
            g = std::clamp(ch(v.arr[1].asNumber()), 0.0f, 1.0f);
            b = std::clamp(ch(v.arr[2].asNumber()), 0.0f, 1.0f);
            if (v.arr.size() >= 4) a = std::clamp(ch(v.arr[3].asNumber()), 0.0f, 1.0f);
            return;
        }
        if (v.type == gamejson::Value::Type::String && v.s.size() == 7 && v.s[0] == '#') {
            auto hex2 = [&](int i) -> float {
                return static_cast<float>(std::stoul(v.s.substr(i, 2), nullptr, 16)) / 255.0f;
            };
            r = hex2(1); g = hex2(3); b = hex2(5);
            return;
        }
        throw std::runtime_error("颜色格式错误（应为 [r,g,b] 或 \"#RRGGBB\"）");
    }

    PrefabPart parsePart(const gamejson::Value& j, const std::string& prefabName, int index) {
        PrefabPart p;
        const std::string where = "预制体 " + prefabName + " 第 " + std::to_string(index) + " 个零件";
        if (!j.isObject()) throw std::runtime_error(where + " 必须是 JSON 对象");
        p.id = j.get("id").asString("");
        const std::string shape = j.get("shape").asString("box");
        if (shape == "cylinder") p.shapeCylinder = true;
        else if (shape != "box") throw std::runtime_error(where + " 未知 shape: " + shape + "（仅支持 box / cylinder）");
        p.segments = std::max(6, j.get("segments").asInt(12));
        p.center = parseVec3(j.get("pos"), "pos", where);
        p.size = parseVec3(j.get("size"), "size", where);
        if (p.shapeCylinder) p.size.z = p.size.x;
        if (p.size.x < 0.0008f || p.size.y < 0.0008f || p.size.z < 0.0008f) {
            throw std::runtime_error(where + " 尺寸必须为正数");
        }
        p.yawDeg = static_cast<float>(j.get("yaw").asNumber(0.0));
        if (j.contains("pivot")) {
            p.pivot = parseVec3(j.get("pivot"), "pivot", where);
            p.hasPivot = true;
        } else {
            p.pivot = p.center;
            p.hasPivot = false;
        }
        float r = 0.8f, g = 0.76f, b = 0.70f, a = 1.0f;
        parseColor(j.get("color"), r, g, b, a);
        p.r = r; p.g = g; p.b = b; p.a = a;
        p.solid = j.get("solid").asBool(true);
        p.physicsSolid = j.get("physicsSolid").asBool(p.solid);
        p.unlit = j.get("unlit").asBool(false);
        p.faceMask = j.get("faceMask").asInt(63);
        return p;
    }

    InteractEffect parseEffect(const gamejson::Value& j, const std::string& where) {
        InteractEffect e;
        if (!j.isObject()) throw std::runtime_error(where + " 的 onUse 元素必须是对象");
        e.type = j.get("type").asString("");
        static const std::set<std::string> kTypes = {"rotate", "move", "light", "color", "note", "sound", "music", "spin"};
        if (kTypes.count(e.type) == 0) throw std::runtime_error(where + " 未知交互效果 type: " + e.type);
        e.target = j.get("target").asString("");
        e.angleOn = static_cast<float>(j.get("angleOn").asNumber(85.0));
        e.angleOff = static_cast<float>(j.get("angleOff").asNumber(0.0));
        e.toOn = parseVec3(j.get("toOn"), "toOn", where, Vec3f{0, 0, 0});
        e.toOff = parseVec3(j.get("toOff"), "toOff", where, Vec3f{0, 0, 0});
        e.intensityOn = static_cast<float>(j.get("intensityOn").asNumber(-1.0));
        e.intensityOff = static_cast<float>(j.get("intensityOff").asNumber(0.0));
        if (j.contains("colorOn")) {
            float r = 1, g = 1, b = 1, a = 1;
            parseColor(j.get("colorOn"), r, g, b, a);
            e.colorOn[0] = r; e.colorOn[1] = g; e.colorOn[2] = b; e.colorOn[3] = a;
        }
        if (j.contains("colorOff")) {
            float r = 0.22f, g = 0.22f, b = 0.24f, a = 1;
            parseColor(j.get("colorOff"), r, g, b, a);
            e.colorOff[0] = r; e.colorOff[1] = g; e.colorOff[2] = b; e.colorOff[3] = a;
        }
        e.collides = j.get("collides").asBool(false);
        e.text = j.get("text").asString("");
        e.title = j.get("title").asString("");
        e.sound = j.get("sound").asString("");
        e.soundOff = j.get("soundOff").asString("");
        e.music = j.get("music").asString("");
        return e;
    }

    InteractSpec parseInteractSpec(const gamejson::Value& ij, const std::string& name, const std::string& where) {
        if (!ij.isObject()) throw std::runtime_error(where + " interact 必须是对象");
        InteractSpec is;
        is.prompt = ij.get("prompt").asString(name);
        is.promptOff = ij.get("promptOff").asString("");
        is.radius = static_cast<float>(ij.get("radius").asNumber(2.4));
        is.initialState = ij.get("state").asInt(0);
        is.noteTitle = ij.get("noteTitle").asString("");
        is.noteText = ij.get("note").asString("");
        const gamejson::Value& onUse = ij.get("onUse");
        if (!onUse.isNull()) {
            if (!onUse.isArray()) throw std::runtime_error(where + " interact.onUse 必须是数组");
            for (size_t i = 0; i < onUse.arr.size(); ++i) {
                is.effects.push_back(parseEffect(onUse.arr[i], where + " onUse[" + std::to_string(i) + "]"));
            }
        }
        return is;
    }

    PhysicalContainerDef parsePhysicalContainer(const gamejson::Value& j, const std::string& where) {
        if (!j.isObject()) throw std::runtime_error(where + " physicalContainer 必须是对象");
        PhysicalContainerDef pc;
        const auto& movingParts = j.get("movingParts");
        if (!movingParts.isNull()) {
            if (!movingParts.isArray()) throw std::runtime_error(where + " physicalContainer.movingParts 必须是数组");
            for (const auto& part : movingParts.arr) pc.movingParts.push_back(part.asString(""));
        }
        const std::string legacyMovingPart = j.get("movingPart").asString("");
        if (pc.movingParts.empty() && !legacyMovingPart.empty()) pc.movingParts.push_back(legacyMovingPart);
        if (pc.movingParts.empty()) throw std::runtime_error(where + " physicalContainer 至少需要一个 movingParts 活动零件");
        for (const auto& part : pc.movingParts) {
            if (part.empty()) throw std::runtime_error(where + " physicalContainer.movingParts 不能包含空零件名");
        }
        pc.movingPart = pc.movingParts.front();
        const auto& colliders = j.get("colliders");
        if (!colliders.isArray() || colliders.arr.empty()) {
            throw std::runtime_error(where + " physicalContainer.colliders 必须是非空数组");
        }
        for (size_t i = 0; i < colliders.arr.size(); ++i) {
            const auto& cj = colliders.arr[i];
            PhysicalContainerColliderDef c;
            c.center = parseVec3(cj.get("pos"), "pos", where + " collider");
            c.size = parseVec3(cj.get("size"), "size", where + " collider");
            if (c.size.x < 0.0008f || c.size.y < 0.0008f || c.size.z < 0.0008f) {
                throw std::runtime_error(where + " 物理容器碰撞板尺寸必须为正数");
            }
            pc.colliders.push_back(c);
        }
        const auto& contents = j.get("contents");
        if (contents.isArray()) {
            for (size_t i = 0; i < contents.arr.size(); ++i) {
                const auto& cj = contents.arr[i];
                PhysicalContentDef c;
                c.localPosition = parseVec3(cj.get("pos"), "pos", where + " content");
                c.size = parseVec3(cj.get("size"), "size", where + " content");
                const std::string shape = cj.get("shape").asString("box");
                if (shape == "cylinder") {
                    c.shapeCylinder = true;
                    c.size.z = c.size.x;
                } else if (shape != "box") {
                    throw std::runtime_error(where + " 容器内容物 shape 仅支持 box / cylinder");
                }
                if (c.size.x < 0.0008f || c.size.y < 0.0008f || c.size.z < 0.0008f) {
                    throw std::runtime_error(where + " 容器内容物尺寸必须为正数");
                }
                c.segments = std::max(6, cj.get("segments").asInt(16));
                const std::string mode = cj.get("mode").asString("dynamic");
                if (mode == "attached") c.attached = true;
                else if (mode != "dynamic") throw std::runtime_error(where + " 容器内容物 mode 仅支持 dynamic / attached");
                c.mass = static_cast<float>(cj.get("mass").asNumber(0.15));
                c.friction = std::max(0.0f, static_cast<float>(cj.get("friction").asNumber(0.55)));
                c.restitution = std::clamp(static_cast<float>(cj.get("restitution").asNumber(0.05)), 0.0f, 1.0f);
                if (!c.attached && c.mass <= 0.0f) throw std::runtime_error(where + " 动态内容物 mass 必须大于 0");
                parseColor(cj.get("color"), c.r, c.g, c.b, c.a);
                pc.contents.push_back(c);
            }
        }
        return pc;
    }

    PrefabDef parsePrefabDef(const std::string& name, const gamejson::Value& j, const std::string& where) {
        PrefabDef def;
        def.name = name;
        if (!j.isObject()) throw std::runtime_error(where + " 预制体定义必须是对象");
        const gamejson::Value& parts = j.get("parts");
        if (!parts.isArray()) throw std::runtime_error(where + " 缺少 parts 数组");
        for (size_t i = 0; i < parts.arr.size(); ++i) {
            def.parts.push_back(parsePart(parts.arr[i], name, static_cast<int>(i)));
        }
        const gamejson::Value& lights = j.get("lights");
        if (lights.isArray()) {
            for (size_t i = 0; i < lights.arr.size(); ++i) {
                const auto& lj = lights.arr[i];
                PrefabLightDef ld;
                ld.id = lj.get("id").asString("light" + std::to_string(i));
                ld.offset = parseVec3(lj.get("offset"), "offset", where);
                float r = 1, g = 0.86f, b = 0.66f, a = 1;
                parseColor(lj.get("color"), r, g, b, a);
                ld.r = r; ld.g = g; ld.b = b;
                ld.intensity = static_cast<float>(lj.get("intensity").asNumber(0.9));
                ld.range = static_cast<float>(lj.get("range").asNumber(7.5));
                ld.onByDefault = lj.get("on").asBool(true);
                def.lights.push_back(ld);
            }
        }

        if (j.contains("physicalContainer")) {
            def.physicalContainer = parsePhysicalContainer(j.get("physicalContainer"), where);
        }

        const gamejson::Value& ij = j.get("interact");
        if (!ij.isNull()) {
            def.hasInteract = true;
            def.interact = parseInteractSpec(ij, name, where);
        }
        const gamejson::Value& interactions = j.get("interactions");
        if (!interactions.isNull()) {
            if (!interactions.isArray() || interactions.arr.empty() || def.hasInteract) {
                throw std::runtime_error(where + " interactions 必须是非空数组，且不能同时保留旧 interact");
            }
            def.hasInteract = true;
            for (const auto& one : interactions.arr) {
                def.interactions.push_back(parseInteractSpec(one, name, where + " interactions"));
            }
        }

        // 严格校验：命名唯一、尺寸/半径合理、效果目标存在
        if (def.parts.empty() && def.lights.empty()) {
            throw std::runtime_error(where + " 预制体没有任何零件或灯光");
        }
        std::set<std::string> partIds, lightIds;
        std::map<std::string, bool> idUnlit;
        for (const auto& p : def.parts) {
            if (p.id.empty()) continue;
            partIds.insert(p.id);
            const auto matIt = idUnlit.find(p.id);
            if (matIt != idUnlit.end() && matIt->second != p.unlit) {
                throw std::runtime_error(where + " 同 id 命名组 " + p.id + " 内 lit 与 unlit 材质混用，请拆成不同 id 或移入静态零件");
            }
            idUnlit[p.id] = p.unlit;
        }
        for (const auto& l : def.lights) {
            if (!lightIds.insert(l.id).second) {
                throw std::runtime_error(where + " 预制体灯光 id 重复: " + l.id);
            }
        }
        if (def.physicalContainer) {
            for (const auto& movingPart : def.physicalContainer->movingParts) {
                if (partIds.count(movingPart) == 0) {
                    throw std::runtime_error(where + " physicalContainer.movingParts 未匹配命名零件: " + movingPart);
                }
            }
        }
        if (def.hasInteract) {
            auto validateInteract = [&](const InteractSpec& is) {
                if (is.prompt.empty()) {
                    throw std::runtime_error(where + " 交互预制体缺少 prompt 提示文本");
                }
                if (is.radius < 0.5f || is.radius > 8.0f) {
                    throw std::runtime_error(where + " 交互半径 radius 必须在 [0.5, 8.0] 内");
                }
                for (const auto& e : is.effects) {
                    if (e.type == "rotate" || e.type == "move" || e.type == "color" || e.type == "spin") {
                        if (partIds.count(e.target) == 0) {
                            throw std::runtime_error(where + " 效果 " + e.type + " 的 target 未匹配命名零件: " + e.target);
                        }
                    } else if (e.type == "light") {
                        if (lightIds.count(e.target) == 0) {
                            throw std::runtime_error(where + " 效果 light 的 target 未匹配灯光 id: " + e.target);
                        }
                    } else if (e.type == "sound" && e.sound.empty()) {
                        throw std::runtime_error(where + " sound 效果缺少 sound 文件名");
                    } else if (e.type == "music" && e.music.empty()) {
                        throw std::runtime_error(where + " music 效果缺少 music 文件名");
                    }
                }
            };
            if (def.interactions.empty()) validateInteract(def.interact);
            else for (const auto& is : def.interactions) validateInteract(is);
        }
        return def;
    }

    Vec3f tintColor(const PlacedPrefab& pp, const PrefabPart& p) {
        return Vec3f{std::clamp(p.r * pp.tintR, 0.0f, 1.0f),
                     std::clamp(p.g * pp.tintG, 0.0f, 1.0f),
                     std::clamp(p.b * pp.tintB, 0.0f, 1.0f)};
    }

    // 计算零件静态水平矩形在世界 XZ 的 AABB（精确处理 part.yaw + instanceYaw 与楼栋 rot）
    void computePartCanonicalBounds(const PrefabPart& p, float instLx, float instLz, float instYawDeg,
                                    float& lx0, float& lz0, float& lx1, float& lz1) {
        const float hx = p.size.x * 0.5f, hz = p.size.z * 0.5f;
        float minX = 1e9f, minZ = 1e9f, maxX = -1e9f, maxZ = -1e9f;
        const float corners[4][2] = {{-hx, -hz}, {hx, -hz}, {hx, hz}, {-hx, hz}};
        for (auto& c : corners) {
            float x1, z1, x2, z2;
            rotateXZ(c[0], c[1], p.yawDeg, x1, z1);
            const float cx = p.center.x + x1, cz = p.center.z + z1;
            rotateXZ(cx, cz, instYawDeg, x2, z2);
            const float lx = instLx + x2, lz = instLz + z2;
            minX = std::min(minX, lx); maxX = std::max(maxX, lx);
            minZ = std::min(minZ, lz); maxZ = std::max(maxZ, lz);
        }
        lx0 = minX; lz0 = minZ; lx1 = maxX; lz1 = maxZ;
    }

} // namespace

Box3 computeChildLocalBoxWorldAABB(const Box3& localBox, float childWorldX, float childWorldY, float childWorldZ, float childWorldYawDeg) {
    Box3 out{1e9f, 1e9f, 1e9f, -1e9f, -1e9f, -1e9f};
    for (int ix = 0; ix < 2; ++ix) {
        for (int iy = 0; iy < 2; ++iy) {
            for (int iz = 0; iz < 2; ++iz) {
                float rx, rz;
                rotateXZ(ix ? localBox.maxX : localBox.minX, iz ? localBox.maxZ : localBox.minZ, childWorldYawDeg, rx, rz);
                const float wx = childWorldX + rx, wz = childWorldZ + rz;
                const float wy = childWorldY + (iy ? localBox.maxY : localBox.minY);
                out.minX = std::min(out.minX, wx); out.maxX = std::max(out.maxX, wx);
                out.minY = std::min(out.minY, wy); out.maxY = std::max(out.maxY, wy);
                out.minZ = std::min(out.minZ, wz); out.maxZ = std::max(out.maxZ, wz);
            }
        }
    }
    return out;
}

void rotateXZ(float x, float z, float yawDeg, float& outX, float& outZ) {
    constexpr float kDeg2Rad = 3.14159265358979323846f / 180.0f;
    const float r = yawDeg * kDeg2Rad;
    const float c = std::cos(r), s = std::sin(r);
    outX = x * c + z * s;
    outZ = -x * s + z * c;
}

void PrefabLibrary::loadFromDirectory(const std::string& dir) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::exists(dir, ec) || !fs::is_directory(dir, ec)) {
        throw std::runtime_error("预制体目录不存在: " + dir);
    }
    std::vector<std::string> files;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        if (entry.is_regular_file() && entry.path().extension() == ".json") {
            files.push_back(entry.path().string());
        }
    }
    std::sort(files.begin(), files.end());
    if (files.empty()) throw std::runtime_error("预制体目录下没有 .json 文件: " + dir);
    for (const auto& f : files) {
        loadFromJsonText(readFileText(f), f);
    }
}

void PrefabLibrary::loadFromJsonText(const std::string& text, const std::string& sourceLabel) {
    gamejson::Value root;
    std::string err;
    if (!gamejson::Value::parse(text, root, &err)) {
        throw std::runtime_error("预制体 JSON 解析失败 (" + sourceLabel + "): " + err);
    }
    const gamejson::Value& table = root.contains("prefabs") ? root.get("prefabs") : root;
    if (!table.isObject()) throw std::runtime_error("预制体文件顶层必须是对象或含 prefabs 对象: " + sourceLabel);
    for (const auto& kv : table.obj) {
        if (defs.count(kv.first) > 0) {
            throw std::runtime_error("预制体重名定义: " + kv.first + " (在 " + sourceLabel + ")");
        }
        defs.emplace(kv.first, parsePrefabDef(kv.first, kv.second, sourceLabel + "/" + kv.first));
    }
}

const PrefabDef& PrefabLibrary::get(const std::string& name) const {
    const auto it = defs.find(name);
    if (it == defs.end()) throw std::runtime_error("未找到预制体定义: " + name);
    return it->second;
}

PrefabScene PrefabScene::parseText(const std::string& text, const PrefabLibrary& lib) {
    gamejson::Value root;
    std::string err;
    if (!gamejson::Value::parse(text, root, &err)) {
        throw std::runtime_error("场景 JSON 解析失败: " + err);
    }
    if (!root.isObject()) throw std::runtime_error("场景 JSON 顶层必须是对象");
    PrefabScene sc;
    sc.name = root.get("name").asString("未命名场景");
    const gamejson::Value& bc = root.get("buildingCenter");
    if (!bc.isArray() || bc.arr.size() < 2) throw std::runtime_error("场景 JSON 缺少 buildingCenter: [cx,cz]");
    sc.matchCx = static_cast<float>(bc.arr[0].asNumber(0));
    sc.matchCz = static_cast<float>(bc.arr[1].asNumber(0));
    const gamejson::Value& inst = root.get("instances");
    if (!inst.isArray()) throw std::runtime_error("场景 JSON 缺少 instances 数组");

    for (size_t i = 0; i < inst.arr.size(); ++i) {
        const auto& j = inst.arr[i];
        const std::string where = "场景 instances[" + std::to_string(i) + "]";
        if (!j.isObject()) throw std::runtime_error(where + " 必须是对象");
        PrefabPlacement p;
        p.prefab = j.get("prefab").asString("");
        (void)lib.get(p.prefab); // 不存在立即抛错
        p.instanceId = j.get("id").asString(p.prefab + "#" + std::to_string(i));
        p.floor = j.get("floor").asInt(1);
        p.room = j.get("room").asInt(-1);
        p.posMode = j.get("posMode").asString(p.room >= 0 ? "room" : "local");
        if (p.posMode != "room" && p.posMode != "local") {
            throw std::runtime_error(where + " posMode 只能是 room 或 local");
        }
        p.pos = parseVec3(j.get("pos"), "pos", where);
        p.yawDeg = static_cast<float>(j.get("yaw").asNumber(0.0));
        p.initialState = j.get("state").asInt(-1);
        if (j.contains("angleOn")) { p.hasAngleOn = true; p.angleOnOverride = static_cast<float>(j.get("angleOn").asNumber(85.0)); }
        if (j.contains("tint")) {
            p.hasTint = true;
            float r = 1, g = 1, b = 1, a = 1;
            parseColor(j.get("tint"), r, g, b, a);
            p.tintR = r; p.tintG = g; p.tintB = b;
        }
        if (j.contains("interact")) {
            const auto& oi = j.get("interact");
            if (!oi.isObject()) throw std::runtime_error(where + " interact 覆盖项必须是对象");
            p.prompt = oi.get("prompt").asString("");
            p.promptOff = oi.get("promptOff").asString("");
            p.noteTitle = oi.get("noteTitle").asString("");
            p.noteText = oi.get("note").asString("");
        }
        sc.placements.push_back(p);
    }
    const gamejson::Value& rt = root.get("roomTitles");
    if (rt.isObject()) {
        for (const auto& kv : rt.obj) sc.roomTitles[kv.first] = kv.second.asString("");
    }
    return sc;
}

PrefabScene PrefabScene::loadFromFile(const std::string& path, const PrefabLibrary& lib) {
    return parseText(readFileText(path), lib);
}

std::vector<PlacedPrefab> applyPrefabSceneToBuilding(BuildingInstance& b,
                                                     const PrefabLibrary& lib,
                                                     const PrefabScene& scene) {
    if (!b.prefabInterior) {
        throw std::runtime_error("楼栋 (cx=" + std::to_string(b.cx) + ") 未开启 prefabInterior 标记，不能套用预制体场景");
    }
    if (std::fabs(b.cx - scene.matchCx) > 0.05f || std::fabs(b.cz - scene.matchCz) > 0.05f) {
        throw std::runtime_error("场景 JSON buildingCenter 与楼栋中心不匹配");
    }

    std::vector<PlacedPrefab> out;
    out.reserve(scene.placements.size());
    std::vector<std::string> boundsErrors;

    for (size_t idx = 0; idx < scene.placements.size(); ++idx) {
        const auto& pl = scene.placements[idx];
        const PrefabDef& def = lib.get(pl.prefab);
        if (pl.floor < 1 || pl.floor > b.floors) {
            throw std::runtime_error("实例 " + pl.instanceId + " 楼层超出范围: " + std::to_string(pl.floor));
        }
        if (pl.posMode == "room") {
            if (pl.room < 0 || static_cast<size_t>(pl.room) >= b.roomsLocal.size()) {
                throw std::runtime_error("实例 " + pl.instanceId + " 使用了 room 模式但 room 索引非法");
            }
        } else if (pl.room >= 0 && static_cast<size_t>(pl.room) >= b.roomsLocal.size()) {
            throw std::runtime_error("实例 " + pl.instanceId + " room 索引超出范围");
        }

        float anchorLx = 0.0f, anchorLz = 0.0f;
        if (pl.posMode == "room" && pl.room >= 0) {
            const auto& rm = b.roomsLocal[static_cast<size_t>(pl.room)];
            anchorLx = (rm.x0 + rm.x1) * 0.5f;
            anchorLz = (rm.z0 + rm.z1) * 0.5f;
        }
        const float instLx = anchorLx + pl.pos.x;
        const float instLz = anchorLz + pl.pos.z;
        const float fy = INTERIOR_FLOOR_Y0 + static_cast<float>(pl.floor - 1) * FLOOR_H;
        const float baseY = fy + pl.pos.y;

        PlacedPrefab pp;
        pp.prefabName = pl.prefab;
        pp.instanceId = pl.instanceId;
        pp.def = &def;
        pp.floor = pl.floor;
        pp.roomIndex = pl.room;
        pp.localOriginX = instLx;
        pp.localOriginZ = instLz;
        pp.baseY = baseY;
        b.localToWorld(instLx, instLz, pp.worldOriginX, pp.worldOriginZ);
        pp.worldYawDeg = pl.yawDeg - static_cast<float>(b.rot) * 90.0f;
        {
            float minX = 1e9f, minY = 1e9f, minZ = 1e9f, maxX = -1e9f, maxY = -1e9f, maxZ = -1e9f;
            for (const auto& part : def.parts) {
                const float rad = part.yawDeg * 3.14159265358979323846f / 180.0f;
                const float ex = std::fabs(part.size.x * 0.5f * std::cos(rad)) + std::fabs(part.size.z * 0.5f * std::sin(rad));
                const float ez = std::fabs(part.size.x * 0.5f * std::sin(rad)) + std::fabs(part.size.z * 0.5f * std::cos(rad));
                minX = std::min(minX, part.center.x - ex); maxX = std::max(maxX, part.center.x + ex);
                minY = std::min(minY, part.center.y - part.size.y * 0.5f); maxY = std::max(maxY, part.center.y + part.size.y * 0.5f);
                minZ = std::min(minZ, part.center.z - ez); maxZ = std::max(maxZ, part.center.z + ez);
            }
            const float fxLocal = def.parts.empty() ? 0.0f : (minX + maxX) * 0.5f;
            const float fyLocal = def.parts.empty() ? 0.0f : (minY + maxY) * 0.5f;
            const float fzLocal = def.parts.empty() ? 0.0f : (minZ + maxZ) * 0.5f;
            float ox = 0.0f, oz = 0.0f;
            rotateXZ(fxLocal, fzLocal, pp.worldYawDeg, ox, oz);
            pp.worldFocusX = pp.worldOriginX + ox;
            pp.worldFocusY = pp.baseY + fyLocal;
            pp.worldFocusZ = pp.worldOriginZ + oz;
        }
        if (pl.hasTint) { pp.tintR = pl.tintR; pp.tintG = pl.tintG; pp.tintB = pl.tintB; }
        if (def.hasInteract) {
            auto configureSpec = [&](InteractSpec is) {
                if (pl.hasAngleOn) {
                    for (auto& ef : is.effects) if (ef.type == "rotate") ef.angleOn = pl.angleOnOverride;
                }
                if (!pl.prompt.empty()) is.prompt = pl.prompt;
                if (!pl.promptOff.empty()) is.promptOff = pl.promptOff;
                if (!pl.noteTitle.empty()) is.noteTitle = pl.noteTitle;
                if (!pl.noteText.empty()) is.noteText = pl.noteText;
                return is;
            };
            if (def.interactions.empty()) {
                pp.interact = configureSpec(def.interact);
                pp.state = (pl.initialState >= 0) ? pl.initialState : def.interact.initialState;
            } else {
                for (const auto& baseSpec : def.interactions) {
                    PlacedInteraction pi;
                    pi.spec = configureSpec(baseSpec);
                    pi.state = (pl.initialState >= 0) ? pl.initialState : baseSpec.initialState;
                    pi.worldFocusX = pp.worldFocusX;
                    pi.worldFocusY = pp.worldFocusY;
                    pi.worldFocusZ = pp.worldFocusZ;
                    for (const auto& ef : pi.spec.effects) {
                        if (ef.type != "move" && ef.type != "rotate" && ef.type != "spin") continue;
                        const PrefabPart* focusPart = def.findPart(ef.target);
                        if (focusPart == nullptr) continue;
                        float ox = 0.0f, oz = 0.0f;
                        rotateXZ(focusPart->center.x, focusPart->center.z, pp.worldYawDeg, ox, oz);
                        pi.focusPart = ef.target;
                        pi.worldFocusX = pp.worldOriginX + ox;
                        pi.worldFocusY = pp.baseY + focusPart->center.y;
                        pi.worldFocusZ = pp.worldOriginZ + oz;
                        break;
                    }
                    pp.interactions.push_back(std::move(pi));
                }
                pp.state = 0;
            }
        } else {
            pp.state = (pl.initialState >= 0) ? pl.initialState : 0;
        }

        for (const auto& part : def.parts) {
            float clx0, clz0, clx1, clz1;
            computePartCanonicalBounds(part, instLx, instLz, pl.yawDeg, clx0, clz0, clx1, clz1);
            const float wy0 = baseY + (part.center.y - part.size.y * 0.5f);
            const float wy1 = baseY + (part.center.y + part.size.y * 0.5f);

            // 房间归属越界检查：实心或可见大件不得穿出本房间隔墙内侧面（允许 0.06m 贴墙嵌入容差）
            if (pl.room >= 0) {
                const auto& rm = b.roomsLocal[static_cast<size_t>(pl.room)];
                const float tol = 0.06f;
                if (clx0 < rm.x0 - tol || clx1 > rm.x1 + tol || clz0 < rm.z0 - tol || clz1 > rm.z1 + tol) {
                    std::ostringstream oss;
                    oss << "实例 " << pl.instanceId << "（预制体 " << pl.prefab << "，" << pl.floor << "F 房间 "
                        << pl.room << "）零件超出房间边界：零件局部范围 x[" << clx0 << "," << clx1 << "] z["
                        << clz0 << "," << clz1 << "]，房间范围 x[" << rm.x0 << "," << rm.x1 << "] z["
                        << rm.z0 << "," << rm.z1 << "]";
                    boundsErrors.push_back(oss.str());
                    continue;
                }
            }

            if (part.solid) {
                Box3 wb = b.localBoxToWorld(clx0, clz0, clx1, clz1, wy0, wy1);
                b.blockers.push_back(wb);
                b.supportBoxes.push_back(wb);
                const Vec3f tc = tintColor(pp, part);
                b.furnitureBoxes.push_back(ColoredBox{wb, tc.x, tc.y, tc.z, 1.0f});
                pp.solidBoxes.push_back(wb);
                if (part.physicsSolid) pp.physicsSolidBoxes.push_back(wb);
            }
        }
        out.push_back(std::move(pp));
    }

    if (!boundsErrors.empty()) {
        std::ostringstream oss;
        oss << "预制体零件超出房间边界（" << boundsErrors.size() << " 处）：";
        for (size_t k = 0; k < std::min<size_t>(boundsErrors.size(), 60); ++k) oss << "\n  " << boundsErrors[k];
        throw std::runtime_error(oss.str());
    }

    // 跨实例大件静态碰撞盒互穿检查（penetration > 0.06m 在三个轴同时成立才报错；椅子塞进桌底因高度分层不会误报）
    std::vector<std::pair<size_t, size_t>> overlapPairs;
    for (size_t i = 0; i < out.size(); ++i) {
        for (size_t j = i + 1; j < out.size(); ++j) {
            for (const auto& a : out[i].solidBoxes) {
                for (const auto& c : out[j].solidBoxes) {
                    const float px = std::min(a.maxX, c.maxX) - std::max(a.minX, c.minX);
                    const float py = std::min(a.maxY, c.maxY) - std::max(a.minY, c.minY);
                    const float pz = std::min(a.maxZ, c.maxZ) - std::max(a.minZ, c.minZ);
                    if (px > 0.06f && py > 0.06f && pz > 0.06f) {
                        overlapPairs.emplace_back(i, j);
                        break;
                    }
                }
                if (!overlapPairs.empty() && overlapPairs.back().first == i && overlapPairs.back().second == j) break;
            }
        }
    }
    if (!overlapPairs.empty()) {
        std::ostringstream oss;
        oss << "预制体家具摆放互穿检查失败（" << overlapPairs.size() << " 处实例相交，最多列前 30 处）：";
        for (size_t k = 0; k < std::min<size_t>(overlapPairs.size(), 30); ++k) {
            oss << "\n  " << out[overlapPairs[k].first].instanceId << "(" << out[overlapPairs[k].first].prefabName << ") 与 "
                << out[overlapPairs[k].second].instanceId << "(" << out[overlapPairs[k].second].prefabName << ") 实体盒重叠";
        }
        throw std::runtime_error(oss.str());
    }

    assertBuildingStructureValid(b);
    return out;
}

} // namespace city
