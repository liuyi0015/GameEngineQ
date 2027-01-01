#include <array>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <unordered_map>

#include "CityAssetDatabase.h"
#include "Config.h"
#include "MeshBuilder.h"
#include "TownExterior.h"

#ifndef CITYBLOCK_SOURCE_DIR
#define CITYBLOCK_SOURCE_DIR "."
#endif

namespace {
    using gamejson::Value;
    namespace fs = std::filesystem;

    Value nums(std::initializer_list<double> values) {
        Value a = Value::ofArray();
        for (double v : values) a.push(Value::ofNum(v));
        return a;
    }
    void writeJson(const fs::path& path, const Value& json, int indent = 0) {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        if (!out) throw std::runtime_error("无法写入 " + path.string());
        out << json.dump(indent) << '\n';
        if (!out) throw std::runtime_error("写入失败 " + path.string());
    }
    bool near(float a, float b) { return std::fabs(a - b) < 0.002f; }
    void require(bool condition, const std::string& message) { if (!condition) throw std::runtime_error(message); }
    void compareBox(const city::Box3& a, const city::Box3& b, const std::string& where) {
        require(near(a.minX, b.minX) && near(a.minY, b.minY) && near(a.minZ, b.minZ) &&
                near(a.maxX, b.maxX) && near(a.maxY, b.maxY) && near(a.maxZ, b.maxZ), where + " Box3 不一致");
    }
    void compareMeshGeometry(const Mesh& expected, const Mesh& actual, const std::string& where) {
        require(expected.vertexCount() == actual.vertexCount() && expected.indices.size() == actual.indices.size(), where + " 顶点/三角形数量不一致");
        if (expected.vertexCount() == 0 && expected.indices.empty()) return;
        require(expected.packedStride == sizeof(Vertex3D) && actual.packedStride == sizeof(Vertex3D), where + " 不是 Vertex3D 紧凑网格");
        std::vector<Vertex3D> a(expected.vertexCount()), b(actual.vertexCount());
        if (!a.empty()) {
            std::memcpy(a.data(), expected.packedVertices.data(), expected.packedVertices.size());
            std::memcpy(b.data(), actual.packedVertices.data(), actual.packedVertices.size());
        }
        auto key = [](const Vertex3D& v) {
            return std::array<float, 12>{v.pos.x, v.pos.y, v.pos.z, v.normal.x, v.normal.y, v.normal.z,
                                         v.color.r, v.color.g, v.color.b, v.color.a, v.uv.x, v.uv.y};
        };
        // 世界空间 AABB 与旋转盒的面顺序不同；按空间桶一对一匹配，不依赖顶点/三角形排列。
        using Cell = std::array<int, 3>;
        struct CellHash {
            size_t operator()(const Cell& c) const {
                size_t h = static_cast<size_t>(static_cast<uint32_t>(c[0]));
                h = h * 16777619u ^ static_cast<uint32_t>(c[1]);
                h = h * 16777619u ^ static_cast<uint32_t>(c[2]);
                return h;
            }
        };
        auto cellOf = [](const glm::vec3& p) {
            constexpr float invCellSize = 100.0f; // 0.01m，大于几何容差且足以限制候选数量
            return Cell{static_cast<int>(std::floor(p.x * invCellSize)),
                        static_cast<int>(std::floor(p.y * invCellSize)),
                        static_cast<int>(std::floor(p.z * invCellSize))};
        };
        std::unordered_map<Cell, std::vector<size_t>, CellHash> buckets;
        for (size_t i = 0; i < b.size(); ++i) buckets[cellOf(b[i].pos)].push_back(i);
        std::vector<bool> matched(b.size(), false);
        for (size_t i = 0; i < a.size(); ++i) {
            const auto x = key(a[i]); const Cell base = cellOf(a[i].pos);
            size_t found = b.size();
            for (int dx = -1; dx <= 1 && found == b.size(); ++dx) for (int dy = -1; dy <= 1 && found == b.size(); ++dy) for (int dz = -1; dz <= 1 && found == b.size(); ++dz) {
                const auto it = buckets.find(Cell{base[0] + dx, base[1] + dy, base[2] + dz});
                if (it == buckets.end()) continue;
                for (size_t candidate : it->second) {
                    if (matched[candidate]) continue;
                    const auto y = key(b[candidate]); bool same = true;
                    for (size_t k = 0; k < x.size(); ++k) same = same && near(x[k], y[k]);
                    if (same) { found = candidate; break; }
                }
            }
            if (found == b.size()) {
                size_t nearest = b.size(); float bestDistance = 1e30f;
                for (size_t candidate = 0; candidate < b.size(); ++candidate) {
                    const auto y = key(b[candidate]);
                    float distance = 0.0f; for (size_t k = 0; k < 3; ++k) distance += (x[k] - y[k]) * (x[k] - y[k]);
                    if (distance < bestDistance) { bestDistance = distance; nearest = candidate; }
                    bool sameGeometry = true;
                    for (size_t k = 0; k < 10; ++k) sameGeometry = sameGeometry && near(x[k], y[k]);
                    if (sameGeometry) {
                        std::cerr << where << " 原始顶点 " << i << " 仅 UV 不一致: expected(" << x[10] << "," << x[11]
                                  << ") actual(" << y[10] << "," << y[11] << ")，回读顶点 " << candidate << '\n';
                    }
                }
                if (nearest != b.size()) {
                    const auto y = key(b[nearest]);
                    std::cerr << where << " 原始顶点 " << i << " 最近回读顶点 " << nearest << "，位置差平方 " << bestDistance << '\n'
                              << "  expected pos(" << x[0] << "," << x[1] << "," << x[2] << ") normal(" << x[3] << "," << x[4] << "," << x[5]
                              << ") color(" << x[6] << "," << x[7] << "," << x[8] << "," << x[9] << ") uv(" << x[10] << "," << x[11] << ")\n"
                              << "  actual   pos(" << y[0] << "," << y[1] << "," << y[2] << ") normal(" << y[3] << "," << y[4] << "," << y[5]
                              << ") color(" << y[6] << "," << y[7] << "," << y[8] << "," << y[9] << ") uv(" << y[10] << "," << y[11] << ")\n";
                }
            }
            require(found != b.size(), where + " 顶点位置/法线/颜色/UV 不一致，原始顶点 " + std::to_string(i));
            matched[found] = true;
        }
    }
    void compareBuilding(const city::BuildingInstance& a, const city::BuildingInstance& b) {
        const std::string where = "楼栋 uid=" + std::to_string(a.uid);
        require(a.uid == b.uid && a.seed == b.seed && a.rot == b.rot && a.floors == b.floors, where + " placement/spec 不一致");
        require(near(a.cx, b.cx) && near(a.cz, b.cz) && near(a.iw, b.iw) && near(a.id, b.id) && near(a.lw, b.lw), where + " 尺寸/坐标不一致");
        require(a.prefabInterior == b.prefabInterior && a.facadeStyle == b.facadeStyle, where + " 风格不一致");
        require(near(a.footprint.minX, b.footprint.minX) && near(a.footprint.minZ, b.footprint.minZ) &&
                near(a.footprint.maxX, b.footprint.maxX) && near(a.footprint.maxZ, b.footprint.maxZ), where + " footprint 不一致");
        auto compareBoxes = [&](const std::vector<city::Box3>& x, const std::vector<city::Box3>& y, const char* name) {
            require(x.size() == y.size(), where + " " + name + " 数量不一致");
            for (size_t i = 0; i < x.size(); ++i) compareBox(x[i], y[i], where + " " + name);
        };
        auto compareColored = [&](const std::vector<city::ColoredBox>& x, const std::vector<city::ColoredBox>& y, const char* name) {
            require(x.size() == y.size(), where + " " + name + " 数量不一致");
            for (size_t i = 0; i < x.size(); ++i) {
                compareBox(x[i].box, y[i].box, where + " " + name);
                require(near(x[i].r, y[i].r) && near(x[i].g, y[i].g) && near(x[i].b, y[i].b) && near(x[i].a, y[i].a), where + " 颜色不一致");
            }
        };
        compareColored(a.wallBoxes, b.wallBoxes, "wallBoxes"); compareColored(a.exteriorBoxes, b.exteriorBoxes, "exteriorBoxes");
        compareColored(a.interiorBoxes, b.interiorBoxes, "interiorBoxes"); compareColored(a.furnitureBoxes, b.furnitureBoxes, "furnitureBoxes");
        compareBoxes(a.blockers, b.blockers, "blockers"); compareBoxes(a.supportBoxes, b.supportBoxes, "supportBoxes");
        compareBoxes(a.nonSolidDecorBoxes, b.nonSolidDecorBoxes, "nonSolidDecorBoxes");
        require(a.lampPoints.size() == b.lampPoints.size() && a.exteriorDoorPoints.size() == b.exteriorDoorPoints.size(), where + " 灯/外门数量不一致");
        for (size_t i = 0; i < a.lampPoints.size(); ++i)
            require(near(a.lampPoints[i].x, b.lampPoints[i].x) && near(a.lampPoints[i].y, b.lampPoints[i].y) && near(a.lampPoints[i].z, b.lampPoints[i].z), where + " 灯点不一致");
        for (size_t i = 0; i < a.exteriorDoorPoints.size(); ++i)
            require(near(a.exteriorDoorPoints[i].x, b.exteriorDoorPoints[i].x) && near(a.exteriorDoorPoints[i].z, b.exteriorDoorPoints[i].z), where + " 外门点不一致");
        require(a.roomsLocal.size() == b.roomsLocal.size() && a.interiorDoorsLocal.size() == b.interiorDoorsLocal.size() &&
                a.roomDoorPtsLocal.size() == b.roomDoorPtsLocal.size(), where + " 房间/内门数据数量不一致");
        for (size_t i = 0; i < a.roomsLocal.size(); ++i) {
            const auto& x = a.roomsLocal[i]; const auto& y = b.roomsLocal[i];
            require(near(x.x0, y.x0) && near(x.z0, y.z0) && near(x.x1, y.x1) && near(x.z1, y.z1), where + " 房间坐标不一致");
        }
        for (size_t i = 0; i < a.interiorDoorsLocal.size(); ++i)
            require(near(a.interiorDoorsLocal[i].x, b.interiorDoorsLocal[i].x) && near(a.interiorDoorsLocal[i].z, b.interiorDoorsLocal[i].z) &&
                    a.interiorDoorsLocal[i].alongX == b.interiorDoorsLocal[i].alongX, where + " 内门不一致");
        for (size_t i = 0; i < a.roomDoorPtsLocal.size(); ++i) {
            require(a.roomDoorPtsLocal[i].size() == b.roomDoorPtsLocal[i].size(), where + " 房间门口落点数量不一致");
            for (size_t k = 0; k < a.roomDoorPtsLocal[i].size(); ++k)
                require(near(a.roomDoorPtsLocal[i][k].x, b.roomDoorPtsLocal[i][k].x) && near(a.roomDoorPtsLocal[i][k].z, b.roomDoorPtsLocal[i][k].z), where + " 房间门口落点不一致");
        }
    }
}

int main(int argc, char** argv) {
    try {
        if (argc > 1 && std::string(argv[1]) == "--validate") {
            const fs::path root = argc > 2 ? fs::path(argv[2]) : fs::path(CITYBLOCK_SOURCE_DIR) / "assets" / "city";
            CityAssetDatabase db; std::string error;
            require(db.load(root.string(), error), "城市资产加载失败: " + error);
            city::CuratedTownPlan plan; db.copyTownPlan(plan);
            for (auto& sector : plan.sectors) {
                db.buildSectorMeshes(sector, true); db.buildSectorMeshes(sector, false); // 完整楼栋加载前，低模也必须可独立绘制
                db.loadSectorBuildings(sector);
                db.buildSectorMeshes(sector, true); db.buildSectorMeshes(sector, false);
                for (const auto& building : sector.buildings) db.buildBuildingInteriorMesh(building);
            }
            db.buildGroundMesh();
            for (const auto& prop : plan.props) db.buildPropMesh(prop);
            std::cout << "只读校验完成: " << db.sectorCount() << " 分桶, " << db.buildingCount()
                      << " 楼栋, " << db.decorationCount() << " 静态装饰, " << plan.props.size() << " 动态道具\n";
            return 0;
        }
        const fs::path output = argc > 1 ? fs::path(argv[1]) : fs::path(CITYBLOCK_SOURCE_DIR) / "assets" / "city";
        fs::create_directories(output / "prefabs" / "buildings");
        fs::create_directories(output / "prefabs" / "buildings" / "coarse");
        fs::create_directories(output / "prefabs" / "sectors");
        std::cout << "[1/4] 离线生成 4x4 城市原始数据...\n";
        const city::CuratedTownPlan plan = city::generateCuratedTown(false);

        Value scene = Value::ofObject();
        scene.set("format", Value::ofStr("cityblock-static-scene-v1"));
        scene.set("gridBlocks", Value::ofInt(4));
        scene.set("groundPrefab", Value::ofStr("ground"));
        Value propPrefabs = Value::ofObject(); propPrefabs.set("crate", Value::ofStr("crate")); propPrefabs.set("bin", Value::ofStr("bin"));
        scene.set("propPrefabs", std::move(propPrefabs));
        writeJson(output / "prefabs" / "ground.json", meshRecipeSetToJson(buildGroundRecipes()));
        for (const char* id : {"crate", "bin"}) {
            MeshRecipe recipe; MeshBuilder mb; mb.recordRecipe = &recipe;
            if (std::string(id) == "crate") mb.addBox({0, 0, 0}, {0.85f, 0.85f, 0.85f}, {0.74f, 0.55f, 0.32f, 1});
            else mb.addBox({0, 0, 0}, {0.72f, 1.1f, 0.72f}, {0.22f, 0.40f, 0.32f, 1});
            writeJson(output / "prefabs" / (std::string(id) + ".json"), meshRecipeToJson(recipe));
        }
        const char* names[4][4] = {
            {"北坡洋房区", "斜阳商店街", "红砖工坊区", "转角塔楼街"},
            {"银杏公园", "钟楼喷泉广场", "中央玻璃商务区", "高层公寓街"},
            {"老城骑楼巷", "樱花庭园", "现代办公区", "糖果色住宅街"},
            {"西南花园住宅", "旧仓库咖啡院", "南郊联排别墅", "东南屋顶花园"}
        };
        Value districts = Value::ofArray();
        for (const auto& row : names) {
            Value r = Value::ofArray(); for (const char* name : row) r.push(Value::ofStr(name)); districts.push(std::move(r));
        }
        scene.set("districts", std::move(districts));
        Value waypoints = Value::ofArray(); for (const auto& p : plan.roadWaypoints) waypoints.push(nums({p.x, p.z}));
        scene.set("roadWaypoints", std::move(waypoints));

        std::cout << "[2/4] 写出楼栋、室内和分桶环境 prefab...\n";
        Value sectors = Value::ofArray();
        size_t buildingCount = 0, propCount = 0, primitiveCount = 0;
        std::unordered_map<uint64_t, const city::BuildingInstance*> originals;
        for (const auto& sec : plan.sectors) {
            Value sj = Value::ofObject();
            sj.set("sx", Value::ofInt(sec.sx)); sj.set("sz", Value::ofInt(sec.sz));
            sj.set("bounds", nums({sec.minX, sec.minZ, sec.maxX, sec.maxZ}));
            const std::string envId = std::to_string(sec.sx) + "_" + std::to_string(sec.sz);
            sj.set("environmentPrefab", Value::ofStr(envId)); sj.set("environmentPos", nums({0, 0, 0}));
            CitySectorAsset env{buildSectorEnvironmentRecipes(plan, sec, true), buildSectorEnvironmentRecipes(plan, sec, false)};
            city::TownSector environmentOnly = sec; environmentOnly.buildings.clear();
            const TownStaticMeshes expectedEnvironment = buildSectorMeshes(plan, environmentOnly, true);
            const TownStaticMeshes directEnvironment = bakeMeshRecipeSet(env.detail);
            if (expectedEnvironment.solid.indices.size() != directEnvironment.solid.indices.size() ||
                expectedEnvironment.emissive.indices.size() != directEnvironment.emissive.indices.size()) {
                throw std::runtime_error("零件录制后直接实例化已不一致 sector=" + std::to_string(sec.sx) + "," + std::to_string(sec.sz) +
                    " solid " + std::to_string(expectedEnvironment.solid.indices.size()) + "/" + std::to_string(directEnvironment.solid.indices.size()) +
                    " emissive " + std::to_string(expectedEnvironment.emissive.indices.size()) + "/" + std::to_string(directEnvironment.emissive.indices.size()));
            }
            Value envJson = Value::ofObject(); envJson.set("format", Value::ofStr("cityblock-sector-prefab-v1"));
            envJson.set("detail", meshRecipeSetToJson(env.detail)); envJson.set("coarse", meshRecipeSetToJson(env.coarse));
            writeJson(output / "prefabs" / "sectors" / (envId + ".json"), envJson);
            primitiveCount += env.detail.solid.size() + env.detail.emissive.size() + env.coarse.solid.size();
            Value buildings = Value::ofArray();
            for (const auto& b : sec.buildings) {
                const std::string id = "building_" + std::to_string(b.uid);
                CityBuildingAsset asset = makeLocalBuildingAsset(b);
                writeJson(output / "prefabs" / "buildings" / (id + ".json"), cityBuildingAssetToJson(asset));
                Value coarseJson = Value::ofObject();
                coarseJson.set("format", Value::ofStr("cityblock-building-coarse-v1"));
                coarseJson.set("coarse", meshRecipeSetToJson(asset.exteriorCoarse));
                writeJson(output / "prefabs" / "buildings" / "coarse" / (id + ".json"), coarseJson, 2);
                primitiveCount += asset.exteriorDetail.solid.size() + asset.exteriorDetail.emissive.size() + asset.exteriorCoarse.solid.size() + asset.interior.size();
                Value placement = Value::ofObject();
                placement.set("uid", Value::ofNum(static_cast<double>(b.uid))); placement.set("seed", Value::ofNum(b.seed));
                placement.set("prefab", Value::ofStr(id)); placement.set("pos", nums({b.cx, 0, b.cz})); placement.set("rot", Value::ofInt(b.rot));
                placement.set("footprint", nums({b.footprint.minX, b.footprint.minZ, b.footprint.maxX, b.footprint.maxZ}));
                placement.set("floors", Value::ofInt(b.floors));
                buildings.push(std::move(placement)); originals[b.uid] = &b; ++buildingCount;
            }
            sj.set("buildings", std::move(buildings));
            Value props = Value::ofArray();
            for (const auto& p : sec.props) {
                Value pj = Value::ofObject(); pj.set("prefab", Value::ofStr(p.sy > 1.0f ? "bin" : "crate"));
                pj.set("pos", nums({p.x, p.z})); pj.set("size", nums({p.sx, p.sy, p.sz})); pj.set("color", nums({p.r, p.g, p.b}));
                props.push(std::move(pj)); ++propCount;
            }
            sj.set("props", std::move(props));
            Value obstacles = Value::ofArray(); for (const auto& a : sec.siteObstacles) obstacles.push(nums({a.minX, a.minZ, a.maxX, a.maxZ}));
            sj.set("siteObstacles", std::move(obstacles)); sectors.push(std::move(sj));
        }
        scene.set("sectors", std::move(sectors));
        writeJson(output / "scene.json", scene, 2);

        std::cout << "[3/4] 用运行时加载器回读并逐楼校验...\n";
        CityAssetDatabase db; std::string error;
        require(db.load(output.string(), error), "运行时资产回读失败: " + error);
        require(db.sectorCount() == plan.sectors.size() && db.buildingCount() == buildingCount, "回读分桶/楼栋总数不一致");
        city::CuratedTownPlan loaded; db.copyTownPlan(loaded);
        require(loaded.sectors.size() == plan.sectors.size() && loaded.roadWaypoints.size() == plan.roadWaypoints.size(), "回读 plan 数量不一致");
        bool mintFound = false;
        for (size_t i = 0; i < plan.sectors.size(); ++i) {
            const auto& a = plan.sectors[i]; auto& b = loaded.sectors[i];
            db.loadSectorBuildings(b);
            require(a.sx == b.sx && a.sz == b.sz && a.buildings.size() == b.buildings.size() && a.props.size() == b.props.size() &&
                    a.siteObstacles.size() == b.siteObstacles.size(), "分桶内容数量不一致");
            for (size_t k = 0; k < a.buildings.size(); ++k) {
                compareBuilding(a.buildings[k], b.buildings[k]);
                const auto& building = a.buildings[k];
                if (std::fabs(building.cx + 24.0f) < 0.05f && std::fabs(building.cz + 45.5f) < 0.05f) {
                    mintFound = true; require(building.prefabInterior && !building.roomsLocal.empty() && !building.interiorDoorsLocal.empty(), "薄荷楼完整室内数据缺失");
                }
                MeshBuilder expectedInterior;
                for (const auto& cb : building.interiorBoxes) {
                    const auto& box = cb.box;
                    expectedInterior.addBox({(box.minX + box.maxX) * 0.5f, (box.minY + box.maxY) * 0.5f, (box.minZ + box.maxZ) * 0.5f},
                                            {box.maxX - box.minX, box.maxY - box.minY, box.maxZ - box.minZ}, {cb.r, cb.g, cb.b, cb.a}, 2.6f, 2.6f, 63);
                }
                const Mesh actualInterior = db.buildBuildingInteriorMesh(building);
                require(expectedInterior.indices.size() == actualInterior.indices.size(), "室内网格实例化三角形数量不一致");
                compareMeshGeometry(expectedInterior.toPackedMesh(), actualInterior, "室内 uid=" + std::to_string(building.uid));
            }
            const TownStaticMeshes expectedDetail = buildSectorMeshes(plan, a, true);
            const TownStaticMeshes actualDetail = db.buildSectorMeshes(b, true);
            if (expectedDetail.solid.indices.size() != actualDetail.solid.indices.size() || expectedDetail.emissive.indices.size() != actualDetail.emissive.indices.size() ||
                expectedDetail.road.indices.size() != actualDetail.road.indices.size() || expectedDetail.walk.indices.size() != actualDetail.walk.indices.size()) {
                throw std::runtime_error("分桶精细网格实例化三角形数量不一致 sector=" + std::to_string(a.sx) + "," + std::to_string(a.sz) +
                    " solid " + std::to_string(expectedDetail.solid.indices.size()) + "/" + std::to_string(actualDetail.solid.indices.size()) +
                    " emissive " + std::to_string(expectedDetail.emissive.indices.size()) + "/" + std::to_string(actualDetail.emissive.indices.size()) +
                    " road " + std::to_string(expectedDetail.road.indices.size()) + "/" + std::to_string(actualDetail.road.indices.size()) +
                    " walk " + std::to_string(expectedDetail.walk.indices.size()) + "/" + std::to_string(actualDetail.walk.indices.size()));
            }
            compareMeshGeometry(expectedDetail.solid, actualDetail.solid, "分桶 solid " + std::to_string(a.sx) + "," + std::to_string(a.sz));
            compareMeshGeometry(expectedDetail.emissive, actualDetail.emissive, "分桶 emissive " + std::to_string(a.sx) + "," + std::to_string(a.sz));
            compareMeshGeometry(expectedDetail.road, actualDetail.road, "分桶 road " + std::to_string(a.sx) + "," + std::to_string(a.sz));
            compareMeshGeometry(expectedDetail.walk, actualDetail.walk, "分桶 walk " + std::to_string(a.sx) + "," + std::to_string(a.sz));
        }
        require(mintFound, "未找到薄荷楼 [-24,-45.5]");
        std::cout << "[4/4] 完成\n"
                  << "  输出: " << output.string() << "\n"
                  << "  分桶: " << db.sectorCount() << ", 楼栋 prefab: " << buildingCount << ", 道具摆放: " << propCount << "\n"
                  << "  道路点: " << plan.roadWaypoints.size() << ", 已序列化零件(含 LOD/室内): " << primitiveCount << "\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "CityBlockAssetExport 失败: " << e.what() << '\n';
        return 1;
    }
}
