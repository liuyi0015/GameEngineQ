#include "CityAssetDatabase.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>

#include "MeshBuilder.h"

namespace {
    using gamejson::Value;

    Value nums(std::initializer_list<double> values) {
        Value a = Value::ofArray();
        for (double v : values) a.push(Value::ofNum(v));
        return a;
    }
    Value boxJson(const city::Box3& b) { return nums({b.minX, b.minY, b.minZ, b.maxX, b.maxY, b.maxZ}); }
    Value aabbJson(const city::AABB& b) { return nums({b.minX, b.minZ, b.maxX, b.maxZ}); }
    Value vec3Json(const city::Vec3f& v) { return nums({v.x, v.y, v.z}); }
    Value vec2Json(const city::Vec2& v) { return nums({v.x, v.z}); }

    city::Box3 readBox(const Value& j) {
        if (!j.isArray() || j.arr.size() != 6) throw std::runtime_error("Box3 必须为 6 元数组");
        return {static_cast<float>(j.arr[0].asNumber()), static_cast<float>(j.arr[1].asNumber()),
                static_cast<float>(j.arr[2].asNumber()), static_cast<float>(j.arr[3].asNumber()),
                static_cast<float>(j.arr[4].asNumber()), static_cast<float>(j.arr[5].asNumber())};
    }
    city::AABB readAabb(const Value& j) {
        if (!j.isArray() || j.arr.size() != 4) throw std::runtime_error("AABB 必须为 4 元数组");
        return {static_cast<float>(j.arr[0].asNumber()), static_cast<float>(j.arr[1].asNumber()),
                static_cast<float>(j.arr[2].asNumber()), static_cast<float>(j.arr[3].asNumber())};
    }
    city::Vec3f readVec3(const Value& j) {
        if (!j.isArray() || j.arr.size() != 3) throw std::runtime_error("Vec3 必须为 3 元数组");
        return {static_cast<float>(j.arr[0].asNumber()), static_cast<float>(j.arr[1].asNumber()), static_cast<float>(j.arr[2].asNumber())};
    }
    city::Vec2 readVec2(const Value& j) {
        if (!j.isArray() || j.arr.size() != 2) throw std::runtime_error("Vec2 必须为 2 元数组");
        return {static_cast<float>(j.arr[0].asNumber()), static_cast<float>(j.arr[1].asNumber())};
    }
    float f(const Value& j, const char* key) { return static_cast<float>(j.get(key).asNumber()); }

    Value coloredBoxJson(const city::ColoredBox& cb) {
        Value j = Value::ofObject();
        j.set("box", boxJson(cb.box)); j.set("color", nums({cb.r, cb.g, cb.b, cb.a}));
        return j;
    }
    city::ColoredBox readColoredBox(const Value& j) {
        city::ColoredBox cb;
        cb.box = readBox(j.get("box"));
        const Value& c = j.get("color");
        if (!c.isArray() || c.arr.size() != 4) throw std::runtime_error("ColoredBox.color 必须为 4 元数组");
        cb.r = static_cast<float>(c.arr[0].asNumber()); cb.g = static_cast<float>(c.arr[1].asNumber());
        cb.b = static_cast<float>(c.arr[2].asNumber()); cb.a = static_cast<float>(c.arr[3].asNumber());
        return cb;
    }
    template <typename T, typename ToJson>
    Value listJson(const std::vector<T>& list, ToJson toJson) {
        Value a = Value::ofArray();
        for (const auto& v : list) a.push(toJson(v));
        return a;
    }
    template <typename T, typename FromJson>
    std::vector<T> readList(const Value& j, FromJson fromJson) {
        if (!j.isArray()) throw std::runtime_error("预期 JSON 数组");
        std::vector<T> out; out.reserve(j.arr.size());
        for (const auto& v : j.arr) out.push_back(fromJson(v));
        return out;
    }

    Value localDataToJson(const city::BuildingInstance& b) {
        Value j = Value::ofObject();
        j.set("iw", Value::ofNum(b.iw)); j.set("id", Value::ofNum(b.id)); j.set("lw", Value::ofNum(b.lw));
        j.set("floors", Value::ofInt(b.floors));
        j.set("groundKind", Value::ofInt(static_cast<int>(b.groundKind)));
        j.set("upperKind", Value::ofInt(static_cast<int>(b.upperKind)));
        j.set("wallColor", nums({b.wallR, b.wallG, b.wallB}));
        j.set("accentColor", nums({b.accentR, b.accentG, b.accentB}));
        j.set("facadeStyle", Value::ofInt(static_cast<int>(b.facadeStyle)));
        j.set("prefabInterior", Value::ofBool(b.prefabInterior));
        j.set("footprint", aabbJson(b.footprint));
        j.set("wallBoxes", listJson<city::ColoredBox>(b.wallBoxes, coloredBoxJson));
        j.set("exteriorBoxes", listJson<city::ColoredBox>(b.exteriorBoxes, coloredBoxJson));
        j.set("interiorBoxes", listJson<city::ColoredBox>(b.interiorBoxes, coloredBoxJson));
        j.set("blockers", listJson<city::Box3>(b.blockers, boxJson));
        j.set("supportBoxes", listJson<city::Box3>(b.supportBoxes, boxJson));
        j.set("nonSolidDecorBoxes", listJson<city::Box3>(b.nonSolidDecorBoxes, boxJson));
        j.set("furnitureBoxes", listJson<city::ColoredBox>(b.furnitureBoxes, coloredBoxJson));
        j.set("lampPoints", listJson<city::Vec3f>(b.lampPoints, vec3Json));
        j.set("exteriorDoorPoints", listJson<city::Vec3f>(b.exteriorDoorPoints, vec3Json));
        Value rooms = Value::ofArray();
        for (const auto& r : b.roomsLocal) rooms.push(nums({r.x0, r.z0, r.x1, r.z1}));
        j.set("roomsLocal", std::move(rooms));
        Value doors = Value::ofArray();
        for (const auto& d : b.interiorDoorsLocal) {
            Value v = Value::ofObject(); v.set("x", Value::ofNum(d.x)); v.set("z", Value::ofNum(d.z));
            v.set("alongX", Value::ofBool(d.alongX)); doors.push(std::move(v));
        }
        j.set("interiorDoorsLocal", std::move(doors));
        Value roomDoors = Value::ofArray();
        for (const auto& room : b.roomDoorPtsLocal) roomDoors.push(listJson<city::Vec2>(room, vec2Json));
        j.set("roomDoorPtsLocal", std::move(roomDoors));
        Value ramps = Value::ofArray();
        for (const auto& r : b.ramps) {
            Value v = Value::ofObject();
            v.set("minX", Value::ofNum(r.minX)); v.set("maxX", Value::ofNum(r.maxX));
            v.set("minZ", Value::ofNum(r.minZ)); v.set("maxZ", Value::ofNum(r.maxZ));
            v.set("alongX", Value::ofBool(r.alongX)); v.set("c0", Value::ofNum(r.c0)); v.set("c1", Value::ofNum(r.c1));
            v.set("h0", Value::ofNum(r.h0)); v.set("h1", Value::ofNum(r.h1)); ramps.push(std::move(v));
        }
        j.set("ramps", std::move(ramps));
        return j;
    }

    city::BuildingInstance localDataFromJson(const Value& j) {
        city::BuildingInstance b;
        b.iw = f(j, "iw"); b.id = f(j, "id"); b.lw = f(j, "lw"); b.floors = j.get("floors").asInt();
        b.groundKind = static_cast<city::BuildingKind>(j.get("groundKind").asInt());
        b.upperKind = static_cast<city::BuildingKind>(j.get("upperKind").asInt());
        const Value& w = j.get("wallColor"); const Value& a = j.get("accentColor");
        if (!w.isArray() || w.arr.size() != 3 || !a.isArray() || a.arr.size() != 3) throw std::runtime_error("楼栋颜色格式错误");
        b.wallR = static_cast<float>(w.arr[0].asNumber()); b.wallG = static_cast<float>(w.arr[1].asNumber()); b.wallB = static_cast<float>(w.arr[2].asNumber());
        b.accentR = static_cast<float>(a.arr[0].asNumber()); b.accentG = static_cast<float>(a.arr[1].asNumber()); b.accentB = static_cast<float>(a.arr[2].asNumber());
        b.facadeStyle = static_cast<city::FacadeStyle>(j.get("facadeStyle").asInt());
        b.prefabInterior = j.get("prefabInterior").asBool(); b.footprint = readAabb(j.get("footprint"));
        b.wallBoxes = readList<city::ColoredBox>(j.get("wallBoxes"), readColoredBox);
        b.exteriorBoxes = readList<city::ColoredBox>(j.get("exteriorBoxes"), readColoredBox);
        b.interiorBoxes = readList<city::ColoredBox>(j.get("interiorBoxes"), readColoredBox);
        b.blockers = readList<city::Box3>(j.get("blockers"), readBox);
        b.supportBoxes = readList<city::Box3>(j.get("supportBoxes"), readBox);
        b.nonSolidDecorBoxes = readList<city::Box3>(j.get("nonSolidDecorBoxes"), readBox);
        b.furnitureBoxes = readList<city::ColoredBox>(j.get("furnitureBoxes"), readColoredBox);
        b.lampPoints = readList<city::Vec3f>(j.get("lampPoints"), readVec3);
        b.exteriorDoorPoints = readList<city::Vec3f>(j.get("exteriorDoorPoints"), readVec3);
        for (const auto& v : j.get("roomsLocal").arr) {
            if (!v.isArray() || v.arr.size() != 4) throw std::runtime_error("roomsLocal 元素格式错误");
            b.roomsLocal.push_back({static_cast<float>(v.arr[0].asNumber()), static_cast<float>(v.arr[1].asNumber()),
                                    static_cast<float>(v.arr[2].asNumber()), static_cast<float>(v.arr[3].asNumber())});
        }
        for (const auto& v : j.get("interiorDoorsLocal").arr)
            b.interiorDoorsLocal.push_back({f(v, "x"), f(v, "z"), v.get("alongX").asBool()});
        for (const auto& room : j.get("roomDoorPtsLocal").arr)
            b.roomDoorPtsLocal.push_back(readList<city::Vec2>(room, readVec2));
        for (const auto& v : j.get("ramps").arr) {
            city::RampSurface r;
            r.minX = f(v, "minX"); r.maxX = f(v, "maxX"); r.minZ = f(v, "minZ"); r.maxZ = f(v, "maxZ");
            r.alongX = v.get("alongX").asBool(); r.c0 = f(v, "c0"); r.c1 = f(v, "c1"); r.h0 = f(v, "h0"); r.h1 = f(v, "h1");
            b.ramps.push_back(r);
        }
        if (b.iw <= 0 || b.id <= 0 || b.floors <= 0) throw std::runtime_error("楼栋 spec 尺寸/层数无效");
        return b;
    }

    glm::vec3 rotateY(const glm::vec3& p, float yawDeg) {
        const float a = yawDeg * 3.14159265358979323846f / 180.0f;
        const float c = std::cos(a), s = std::sin(a);
        return {p.x * c + p.z * s, p.y, -p.x * s + p.z * c};
    }
    glm::vec3 worldToAsset(const city::BuildingInstance& b, const city::Vec3f& p) {
        return rotateY({p.x - b.cx, p.y, p.z - b.cz}, 90.0f * static_cast<float>(b.rot));
    }
    city::Vec3f assetToWorld(const CityBuildingPlacement& p, const city::Vec3f& v) {
        const glm::vec3 r = rotateY({v.x, v.y, v.z}, -90.0f * static_cast<float>(p.rot));
        return {r.x + p.cx, r.y, r.z + p.cz};
    }
    template <typename PointTransform>
    city::Box3 transformBox(const city::Box3& b, PointTransform point) {
        const city::Vec3f corners[4] = {{b.minX, b.minY, b.minZ}, {b.maxX, b.minY, b.minZ},
                                        {b.maxX, b.minY, b.maxZ}, {b.minX, b.minY, b.maxZ}};
        city::Vec3f p = point(corners[0]);
        city::Box3 out{p.x, b.minY, p.z, p.x, b.maxY, p.z};
        for (int i = 1; i < 4; ++i) {
            p = point(corners[i]); out.minX = std::min(out.minX, p.x); out.maxX = std::max(out.maxX, p.x);
            out.minZ = std::min(out.minZ, p.z); out.maxZ = std::max(out.maxZ, p.z);
        }
        return out;
    }
    template <typename BoxTransform>
    void transformBoxes(std::vector<city::Box3>& boxes, BoxTransform transform) {
        for (auto& b : boxes) b = transform(b);
    }
    template <typename BoxTransform>
    void transformColoredBoxes(std::vector<city::ColoredBox>& boxes, BoxTransform transform) {
        for (auto& b : boxes) b.box = transform(b.box);
    }

    Value readJsonFile(const std::filesystem::path& path) {
        std::ifstream in(path, std::ios::binary);
        if (!in) throw std::runtime_error("JSON 文件打不开: " + path.string());
        std::ostringstream ss; ss << in.rdbuf();
        Value j; std::string error;
        if (!Value::parse(ss.str(), j, &error)) throw std::runtime_error("JSON 解析失败: " + path.string() + ": " + error);
        return j;
    }
}

city::BuildingInstance instantiateBuildingAsset(const CityBuildingAsset& asset, const CityBuildingPlacement& placement) {
    city::BuildingInstance out = asset.local;
    out.uid = placement.uid; out.seed = placement.seed; out.cx = placement.cx; out.cz = placement.cz; out.rot = placement.rot & 3;
    auto point = [&](const city::Vec3f& p) { return assetToWorld(placement, p); };
    auto box = [&](const city::Box3& b) { return transformBox(b, point); };
    transformColoredBoxes(out.wallBoxes, box); transformColoredBoxes(out.exteriorBoxes, box);
    transformColoredBoxes(out.interiorBoxes, box); transformColoredBoxes(out.furnitureBoxes, box);
    transformBoxes(out.blockers, box); transformBoxes(out.supportBoxes, box); transformBoxes(out.nonSolidDecorBoxes, box);
    for (auto& p : out.lampPoints) p = point(p);
    for (auto& p : out.exteriorDoorPoints) p = point(p);
    const city::Box3 fp{out.footprint.minX, 0, out.footprint.minZ, out.footprint.maxX, 0, out.footprint.maxZ};
    const city::Box3 worldFp = box(fp);
    out.footprint = {worldFp.minX, worldFp.minZ, worldFp.maxX, worldFp.maxZ};
    return out;
}

gamejson::Value cityBuildingAssetToJson(const CityBuildingAsset& asset) {
    Value j = Value::ofObject();
    j.set("format", Value::ofStr("cityblock-building-prefab-v1"));
    j.set("coordinateSpace", Value::ofStr("building-center-origin; rooms-use-canonical-plan-coordinates"));
    j.set("spec", localDataToJson(asset.local)); // spec 与几何数据共用字段，避免两份楼层/户型定义漂移
    j.set("exteriorDetail", meshRecipeSetToJson(asset.exteriorDetail));
    j.set("exteriorCoarse", meshRecipeSetToJson(asset.exteriorCoarse));
    j.set("interior", meshRecipeToJson(asset.interior));
    return j;
}

bool cityBuildingAssetFromJson(const gamejson::Value& json, CityBuildingAsset& out, std::string& error) {
    try {
        if (json.get("format").asString() != "cityblock-building-prefab-v1") throw std::runtime_error("楼栋 prefab format 不匹配");
        out.local = localDataFromJson(json.get("spec"));
        if (!meshRecipeSetFromJson(json.get("exteriorDetail"), out.exteriorDetail, error) ||
            !meshRecipeSetFromJson(json.get("exteriorCoarse"), out.exteriorCoarse, error) ||
            !meshRecipeFromJson(json.get("interior"), out.interior, error)) return false;
        return true;
    } catch (const std::exception& e) { error = e.what(); return false; }
}

bool CityAssetDatabase::load(const std::string& rootDirectory, std::string& error) {
    shutdownStreaming();
    try {
        root_ = rootDirectory;
        plan_ = {}; buildings_.clear(); buildingCoarse_.clear(); buildingAssetRefs_.clear(); loadedBuildingSectors_.clear();
        sectorAssets_.clear(); placements_.clear(); buildingPrefabByUid_.clear();
        propRecipes_.clear(); decorationAssets_.clear(); sectorDecorations_.clear(); decorationCount_ = 0; districts_.clear();
        const std::filesystem::path root(root_);
        const Value scene = readJsonFile(root / "scene.json");
        if (scene.get("format").asString() != "cityblock-static-scene-v1") throw std::runtime_error("scene.json format 不匹配");
        gridBlocks_ = scene.get("gridBlocks").asInt();
        if (gridBlocks_ != 4) throw std::runtime_error("静态城市 scene 必须为 4×4 街区");

        if (!meshRecipeSetFromJson(readJsonFile(root / "prefabs" / (scene.get("groundPrefab").asString("ground") + ".json")), ground_, error)) return false;
        for (const auto& [id, file] : scene.get("propPrefabs").obj) {
            MeshRecipe recipe;
            if (!meshRecipeFromJson(readJsonFile(root / "prefabs" / (file.asString() + ".json")), recipe, error)) return false;
            propRecipes_[id] = std::move(recipe);
        }
        for (const auto& [id, file] : scene.get("decorationPrefabs").obj) {
            const Value json = readJsonFile(root / "prefabs" / "decor" / (file.asString() + ".json"));
            if (json.get("format").asString() != "cityblock-decoration-prefab-v1") throw std::runtime_error("装饰 prefab format 不匹配: " + id);
            CitySectorAsset asset;
            if (!meshRecipeSetFromJson(json.get("detail"), asset.detail, error) ||
                !meshRecipeSetFromJson(json.get("coarse"), asset.coarse, error)) return false;
            decorationAssets_[id] = std::move(asset);
        }
        for (const auto& row : scene.get("districts").arr) {
            std::vector<std::string> names;
            for (const auto& name : row.arr) names.push_back(name.asString());
            districts_.push_back(std::move(names));
        }
        if (districts_.size() != static_cast<size_t>(gridBlocks_)) throw std::runtime_error("districts 行数不等于 gridBlocks");
        for (const auto& row : districts_) if (row.size() != static_cast<size_t>(gridBlocks_)) throw std::runtime_error("districts 列数不等于 gridBlocks");
        plan_.roadWaypoints = readList<city::Vec2>(scene.get("roadWaypoints"), readVec2);

        const size_t expectedSectors = static_cast<size_t>((gridBlocks_ + 1) * (gridBlocks_ + 1));
        if (!scene.get("sectors").isArray() || scene.get("sectors").arr.size() != expectedSectors) throw std::runtime_error("scene 分桶数量错误");
        for (const auto& sj : scene.get("sectors").arr) {
            city::TownSector sec;
            sec.sx = sj.get("sx").asInt(); sec.sz = sj.get("sz").asInt(); sec.generated = true;
            const Value& bounds = sj.get("bounds");
            if (!bounds.isArray() || bounds.arr.size() != 4) throw std::runtime_error("sector bounds 格式错误");
            sec.minX = static_cast<float>(bounds.arr[0].asNumber()); sec.minZ = static_cast<float>(bounds.arr[1].asNumber());
            sec.maxX = static_cast<float>(bounds.arr[2].asNumber()); sec.maxZ = static_cast<float>(bounds.arr[3].asNumber());
            const std::string envId = sj.get("environmentPrefab").asString();
            CitySectorAsset env;
            const Value envJson = readJsonFile(root / "prefabs" / "sectors" / (envId + ".json"));
            if (!meshRecipeSetFromJson(envJson.get("detail"), env.detail, error) || !meshRecipeSetFromJson(envJson.get("coarse"), env.coarse, error)) return false;
            if (!sectorAssets_.emplace(std::make_pair(sec.sx, sec.sz), std::move(env)).second) throw std::runtime_error("重复 sector 索引");

            for (const auto& bj : sj.get("buildings").arr) {
                CityBuildingPlacement p;
                p.uid = static_cast<uint64_t>(bj.get("uid").asNumber()); p.seed = static_cast<uint32_t>(bj.get("seed").asNumber());
                p.prefab = bj.get("prefab").asString(); p.rot = bj.get("rot").asInt();
                const Value& pos = bj.get("pos");
                if (!pos.isArray() || pos.arr.size() != 3) throw std::runtime_error("building pos 必须为 [cx,0,cz]");
                p.cx = static_cast<float>(pos.arr[0].asNumber()); p.cz = static_cast<float>(pos.arr[2].asNumber());
                p.footprint = readAabb(bj.get("footprint"));
                p.floors = bj.get("floors").asInt();
                if (p.floors <= 0) throw std::runtime_error("scene 楼栋索引缺少有效 floors");
                if (placements_.contains(p.uid)) throw std::runtime_error("重复 building uid");
                placements_[p.uid] = p; buildingPrefabByUid_[p.uid] = p.prefab;
                sec.buildings.push_back(buildingShell(p.uid));
            }
            for (const auto& pj : sj.get("props").arr) {
                city::PropSpawn p;
                const Value& pos = pj.get("pos"); const Value& size = pj.get("size"); const Value& color = pj.get("color");
                if (!pos.isArray() || pos.arr.size() != 2 || !size.isArray() || size.arr.size() != 3 || !color.isArray() || color.arr.size() != 3)
                    throw std::runtime_error("prop pos/size/color 格式错误");
                p.x = static_cast<float>(pos.arr[0].asNumber()); p.z = static_cast<float>(pos.arr[1].asNumber());
                p.sx = static_cast<float>(size.arr[0].asNumber()); p.sy = static_cast<float>(size.arr[1].asNumber()); p.sz = static_cast<float>(size.arr[2].asNumber());
                p.r = static_cast<float>(color.arr[0].asNumber()); p.g = static_cast<float>(color.arr[1].asNumber()); p.b = static_cast<float>(color.arr[2].asNumber());
                p.prefabId = pj.get("prefab").asString();
                if (!propRecipes_.contains(p.prefabId)) throw std::runtime_error("prop 引用了不存在的 prefab: " + p.prefabId);
                sec.props.push_back(p); plan_.props.push_back(p);
            }
            sec.siteObstacles = readList<city::AABB>(sj.get("siteObstacles"), readAabb);
            for (const auto& dj : sj.get("decorations").arr) {
                CityDecorationPlacement p;
                p.prefab = dj.get("prefab").asString(); p.rot = dj.get("rot").asInt() & 3;
                const Value& pos = dj.get("pos");
                if (!pos.isArray() || pos.arr.size() != 3) throw std::runtime_error("decoration pos 必须为 [x,0,z]");
                p.x = static_cast<float>(pos.arr[0].asNumber()); p.z = static_cast<float>(pos.arr[2].asNumber());
                if (!decorationAssets_.contains(p.prefab)) throw std::runtime_error("装饰引用了不存在的 prefab: " + p.prefab);
                const Value& obstacle = dj.get("obstacle");
                if (!obstacle.isNull()) {
                    if (!obstacle.isArray() || obstacle.arr.size() != 4) throw std::runtime_error("decoration obstacle 必须为 [minX,minZ,maxX,maxZ]");
                    city::Box3 local{static_cast<float>(obstacle.arr[0].asNumber()), 0.0f, static_cast<float>(obstacle.arr[1].asNumber()),
                                     static_cast<float>(obstacle.arr[2].asNumber()), 0.0f, static_cast<float>(obstacle.arr[3].asNumber())};
                    auto point = [&](const city::Vec3f& v) {
                        const glm::vec3 r = rotateY({v.x, 0.0f, v.z}, -90.0f * static_cast<float>(p.rot));
                        return city::Vec3f{r.x + p.x, 0.0f, r.z + p.z};
                    };
                    const city::Box3 world = transformBox(local, point);
                    sec.siteObstacles.push_back({world.minX, world.minZ, world.maxX, world.maxZ});
                }
                sectorDecorations_[{sec.sx, sec.sz}].push_back(std::move(p));
                ++decorationCount_;
            }
            plan_.sectors.push_back(std::move(sec));
        }
        if (sectorAssets_.size() != expectedSectors || placements_.empty()) throw std::runtime_error("城市资产没有完整加载");
        // 真实低模与完整楼栋分离：全城低模数据量很小，启动即读；高清、室内和碰撞仍按近处需求后台加载。
        for (const auto& [uid, placement] : placements_) {
            (void)uid;
            if (buildingCoarse_.contains(placement.prefab)) continue;
            const Value json = readJsonFile(root / "prefabs" / "buildings" / "coarse" / (placement.prefab + ".json"));
            if (json.get("format").asString() != "cityblock-building-coarse-v1")
                throw std::runtime_error("楼栋低模 prefab format 不匹配: " + placement.prefab);
            MeshRecipeSet coarse;
            if (!meshRecipeSetFromJson(json.get("coarse"), coarse, error)) return false;
            buildingCoarse_.emplace(placement.prefab, std::move(coarse));
        }
        return true;
    } catch (const std::exception& e) { error = e.what(); return false; }
}

CityBuildingAsset& CityAssetDatabase::acquireBuildingAsset(const std::string& prefab) {
    auto it = buildings_.find(prefab);
    if (it != buildings_.end()) return it->second;
    CityBuildingAsset asset;
    std::string error;
    if (!cityBuildingAssetFromJson(readJsonFile(std::filesystem::path(root_) / "prefabs" / "buildings" / (prefab + ".json")), asset, error))
        throw std::runtime_error("楼栋 prefab " + prefab + ": " + error);
    return buildings_.emplace(prefab, std::move(asset)).first->second;
}

city::BuildingInstance CityAssetDatabase::buildingShell(uint64_t uid) const {
    const CityBuildingPlacement& p = placements_.at(uid);
    city::BuildingInstance out;
    out.uid = p.uid; out.seed = p.seed; out.cx = p.cx; out.cz = p.cz; out.rot = p.rot & 3;
    out.footprint = p.footprint; out.floors = p.floors;
    return out;
}

bool CityAssetDatabase::sectorBuildingsLoaded(const city::TownSector& sector) const {
    return loadedBuildingSectors_.contains({sector.sx, sector.sz});
}

void CityAssetDatabase::loadSectorBuildings(city::TownSector& sector) {
    const std::pair<int, int> key{sector.sx, sector.sz};
    if (loadedBuildingSectors_.contains(key)) return;
    std::vector<const CityBuildingAsset*> assets;
    assets.reserve(sector.buildings.size());
    for (const auto& building : sector.buildings) {
        const auto& p = placements_.at(building.uid);
        assets.push_back(&acquireBuildingAsset(p.prefab));
    }
    for (size_t i = 0; i < sector.buildings.size(); ++i) {
        const uint64_t uid = sector.buildings[i].uid;
        const auto& p = placements_.at(uid);
        sector.buildings[i] = instantiateBuildingAsset(*assets[i], p);
        ++buildingAssetRefs_[p.prefab];
    }
    loadedBuildingSectors_.insert(key);
}

void CityAssetDatabase::requestBuildingAsset(const std::string& prefab) {
    if (buildings_.contains(prefab) || buildingLoadsRequested_.contains(prefab)) return;
    buildingLoadsRequested_.insert(prefab);
    buildingLoadQueue_.push_back(prefab);
}

void CityAssetDatabase::pumpBuildingAssetLoads() {
    // future 只传递纯资产数据；文件、JSON DOM 和 MeshRecipe 均不与其他任务共享。
    for (auto it = buildingLoadTasks_.begin(); it != buildingLoadTasks_.end();) {
        if (it->result.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready) {
            ++it;
            continue;
        }
        const std::string prefab = it->prefab;
        try {
            CityBuildingAsset asset = it->result.get();
            if (!buildings_.contains(prefab)) buildings_.emplace(prefab, std::move(asset));
        } catch (const std::exception& e) {
            buildingLoadsRequested_.erase(prefab);
            buildingLoadTasks_.erase(it);
            throw std::runtime_error("后台加载楼栋 prefab " + prefab + ": " + e.what());
        }
        buildingLoadsRequested_.erase(prefab);
        it = buildingLoadTasks_.erase(it);
    }
    while (buildingLoadTasks_.size() < MAX_BUILDING_LOAD_TASKS && !buildingLoadQueue_.empty()) {
        const std::string prefab = std::move(buildingLoadQueue_.front());
        buildingLoadQueue_.pop_front();
        const std::string root = root_;
        buildingLoadTasks_.push_back({prefab, std::async(std::launch::async, [root, prefab]() {
            CityBuildingAsset asset;
            std::string error;
            if (!cityBuildingAssetFromJson(readJsonFile(std::filesystem::path(root) / "prefabs" / "buildings" / (prefab + ".json")), asset, error))
                throw std::runtime_error(error);
            return asset;
        })});
    }
}

bool CityAssetDatabase::streamSectorBuildings(city::TownSector& sector) {
    if (sectorBuildingsLoaded(sector)) return true;
    for (const auto& building : sector.buildings) {
        requestBuildingAsset(placements_.at(building.uid).prefab);
    }
    pumpBuildingAssetLoads();
    for (const auto& building : sector.buildings) {
        if (!buildings_.contains(placements_.at(building.uid).prefab)) return false;
    }

    std::vector<const CityBuildingAsset*> assets;
    assets.reserve(sector.buildings.size());
    for (const auto& building : sector.buildings) {
        assets.push_back(&buildings_.at(placements_.at(building.uid).prefab));
    }
    for (size_t i = 0; i < sector.buildings.size(); ++i) {
        const uint64_t uid = sector.buildings[i].uid;
        const auto& p = placements_.at(uid);
        sector.buildings[i] = instantiateBuildingAsset(*assets[i], p);
        ++buildingAssetRefs_[p.prefab];
    }
    loadedBuildingSectors_.insert({sector.sx, sector.sz});
    return true;
}

void CityAssetDatabase::shutdownStreaming() {
    buildingLoadQueue_.clear();
    for (auto& task : buildingLoadTasks_) {
        if (task.result.valid()) task.result.wait();
    }
    buildingLoadTasks_.clear();
    buildingLoadsRequested_.clear();
}

void CityAssetDatabase::unloadSectorBuildings(city::TownSector& sector) {
    const std::pair<int, int> key{sector.sx, sector.sz};
    if (!loadedBuildingSectors_.contains(key)) return;
    for (auto& building : sector.buildings) {
        const uint64_t uid = building.uid;
        const std::string prefab = buildingPrefabByUid_.at(uid);
        building = buildingShell(uid);
        auto ref = buildingAssetRefs_.find(prefab);
        if (ref == buildingAssetRefs_.end() || ref->second == 0) throw std::logic_error("楼栋资产引用计数错误");
        if (--ref->second == 0) {
            buildingAssetRefs_.erase(ref);
            buildings_.erase(prefab);
        }
    }
    loadedBuildingSectors_.erase(key);
}

void CityAssetDatabase::copyTownPlan(city::CuratedTownPlan& out) const { out = plan_; }

TownStaticMeshes CityAssetDatabase::buildSectorMeshes(const city::TownSector& sector, bool detailed) const {
    const auto envIt = sectorAssets_.find({sector.sx, sector.sz});
    if (envIt == sectorAssets_.end()) throw std::runtime_error("缺少分桶环境 prefab");
    MeshRecipeSet recipes = detailed ? envIt->second.detail : envIt->second.coarse;
    MeshBuilder road, walk, solid, emissive;
    appendMeshRecipe(road, recipes.road); appendMeshRecipe(walk, recipes.walk);
    appendMeshRecipe(solid, recipes.solid); appendMeshRecipe(emissive, recipes.emissive);
    const auto decorationIt = sectorDecorations_.find({sector.sx, sector.sz});
    if (decorationIt != sectorDecorations_.end()) {
        for (const auto& placement : decorationIt->second) {
            const CitySectorAsset& asset = decorationAssets_.at(placement.prefab);
            const MeshRecipeSet& decoration = detailed ? asset.detail : asset.coarse;
            const glm::vec3 offset(placement.x, 0.0f, placement.z);
            const float yaw = -90.0f * static_cast<float>(placement.rot);
            appendMeshRecipe(road, decoration.road, offset, yaw); appendMeshRecipe(walk, decoration.walk, offset, yaw);
            appendMeshRecipe(solid, decoration.solid, offset, yaw); appendMeshRecipe(emissive, decoration.emissive, offset, yaw);
        }
    }
    for (const auto& b : sector.buildings) {
        const std::string& prefab = buildingPrefabByUid_.at(b.uid);
        const auto assetIt = buildings_.find(prefab);
        const MeshRecipeSet* ext = nullptr;
        if (assetIt != buildings_.end()) {
            ext = detailed ? &assetIt->second.exteriorDetail : &assetIt->second.exteriorCoarse;
        } else {
            const auto coarseIt = buildingCoarse_.find(prefab);
            if (coarseIt == buildingCoarse_.end()) throw std::logic_error("缺少楼栋低模 prefab: " + prefab);
            ext = &coarseIt->second;
        }
        const glm::vec3 offset(b.cx, 0, b.cz); const float yaw = -90.0f * static_cast<float>(b.rot);
        appendMeshRecipe(solid, ext->solid, offset, yaw); appendMeshRecipe(emissive, ext->emissive, offset, yaw);
    }
    TownStaticMeshes out;
    out.road = road.toPackedMesh(); out.walk = walk.toPackedMesh(); out.solid = solid.toPackedMesh(); out.emissive = emissive.toPackedMesh();
    return out;
}

Mesh CityAssetDatabase::buildBuildingInteriorMesh(const city::BuildingInstance& building) const {
    const auto assetIt = buildings_.find(buildingPrefabByUid_.at(building.uid));
    MeshBuilder mb;
    appendMeshRecipe(mb, assetIt->second.interior, {building.cx, 0, building.cz}, -90.0f * static_cast<float>(building.rot));
    return mb.toPackedMesh();
}

Mesh CityAssetDatabase::buildGroundMesh() const {
    MeshBuilder mb; appendMeshRecipe(mb, ground_.solid); return mb.toPackedMesh();
}

Mesh CityAssetDatabase::buildPropMesh(const city::PropSpawn& prop) const {
    const auto it = propRecipes_.find(prop.prefabId);
    if (it == propRecipes_.end()) throw std::runtime_error("缺少道具 prefab: " + prop.prefabId);
    MeshBuilder mb; appendMeshRecipe(mb, it->second); return mb.toMesh();
}

const std::string& CityAssetDatabase::districtName(float x, float z) const {
    static const std::string unknown = "夕坂";
    if (districts_.empty()) return unknown;
    const int half = gridBlocks_ / 2;
    int bx = 0, bz = 0; float bestX = 1e9f, bestZ = 1e9f;
    for (int i = 0; i < gridBlocks_; ++i) {
        const float c = (static_cast<float>(i - half) + 0.5f) * city::CHUNK_PITCH;
        if (std::fabs(x - c) < bestX) { bestX = std::fabs(x - c); bx = i; }
        if (std::fabs(z - c) < bestZ) { bestZ = std::fabs(z - c); bz = i; }
    }
    return districts_[static_cast<size_t>(bz)][static_cast<size_t>(bx)];
}
