#include "TestFramework.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <set>
#include <stdexcept>
#include <vector>

#include "core/Json.h"
#include "terrain/TerrainMap.h"
#include "terrain/TerrainSurvey.h"
#include "terrain/Vegetation.h"
#include "terrain/WaterSurface.h"
#include "settlement/VillagePlan.h"
#include "settlement/VillageHistory.h"

TEST_CASE("riverworld/terrain generation is deterministic per seed and differs across seeds") {
    using namespace riverworld::terrain;
    TerrainParams p = TerrainParams::makeDefault();
    p.worldSize = 1536.0f; p.cellSize = 8.0f; // 小画布单测快
    TerrainMap a = generateTerrain(p);
    TerrainMap b = generateTerrain(p);
    CHECK_EQ(a.cols, b.cols);
    CHECK_EQ(a.rows, b.rows);
    bool identical = true;
    for (size_t i = 0; i < a.heights.size(); ++i) if (a.heights[i] != b.heights[i]) identical = false;
    CHECK_TRUE(identical);

    TerrainParams p2 = p; p2.seed += 1;
    TerrainMap c = generateTerrain(p2);
    int diffCount = 0;
    for (size_t i = 0; i < a.heights.size(); ++i) if (std::abs(a.heights[i] - c.heights[i]) > 1e-4f) ++diffCount;
    CHECK_TRUE(diffCount > static_cast<int>(a.heights.size() / 10));
}

TEST_CASE("riverworld/terrain river carves below water level along control points and banks rise") {
    using namespace riverworld::terrain;
    TerrainParams p = TerrainParams::makeDefault(); // 全尺寸画布，保证控制点都在界内
    TerrainMap m = generateTerrain(p);
    // Catmull-Rom 样条严格经过每个控制点（非端点内部控制点 t=0 处精确等于控制点坐标）
    const size_t n = p.mainRiverControlPoints.size();
    int belowWaterHits = 0, bankRiseHits = 0;
    for (size_t i = 1; i + 1 < n; ++i) {
        const auto cp = p.mainRiverControlPoints[i];
        const float hCenter = m.heightAt(cp.x, cp.z);
        // 沿 X 向两侧 ±40m 的岸顶高度应明显高于水面（法向粗略近似即可满足 >1.8m 判据）
        const float hLeft = m.heightAt(cp.x - 40.0f, cp.z);
        const float hRight = m.heightAt(cp.x + 40.0f, cp.z);
        if (hCenter < p.waterLevel - 0.5f) ++belowWaterHits;
        if (std::max(hLeft, hRight) > p.waterLevel + 1.8f) ++bankRiseHits;
    }
    CHECK_TRUE(belowWaterHits >= 4);
    CHECK_TRUE(bankRiseHits >= 4);
    CHECK_TRUE(m.heightAt(1e7f, 1e7f) > -100.0f); // 界外钳制不崩
}

TEST_CASE("riverworld/terrain land classes separate water flat valley and steep slopes sanely") {
    using namespace riverworld::terrain;
    TerrainParams p = TerrainParams::makeDefault();
    p.worldSize = 3072.0f; p.cellSize = 6.0f;
    TerrainMap m = generateTerrain(p);
    CHECK_EQ(static_cast<int>(m.classes.size()), m.cols * m.rows);
    size_t flat = 0, water = 0;
    for (size_t i = 0; i < m.classes.size(); ++i) {
        if (m.classes[i] == LandClass::FlatBuildable) {
            ++flat;
            CHECK_TRUE(m.slopeDeg[i] < 4.5f);
            CHECK_TRUE(m.heights[i] >= m.params.waterLevel + 1.6f);
        }
        if (m.classes[i] == LandClass::Water) ++water;
    }
    CHECK_TRUE(flat > m.classes.size() / 20); // 河谷冲积平原必须留出成片宜建地
    CHECK_TRUE(water > 100);
    CHECK_TRUE(m.recommendedSite.meanBuildability > 0.5f);
    CHECK_TRUE(m.buildabilityAt(m.recommendedSite.centerX, m.recommendedSite.centerZ) > 0.2f);
}

TEST_CASE("riverworld/terrain survey PNG writer outputs valid signature and non-trivial file") {
    using namespace riverworld::terrain;
    TerrainParams p = TerrainParams::makeDefault();
    p.worldSize = 1024.0f; p.cellSize = 8.0f;
    TerrainMap m = generateTerrain(p);
    SurveyImage img = renderTerrainSurvey(m, 256, SurveyMode::Composite);
    CHECK_EQ(img.width, 256);
    const std::string path = "test_terrain_survey_out.png";
    std::remove(path.c_str());
    saveSurveyPng(path, img);
    FILE* f = std::fopen(path.c_str(), "rb");
    CHECK_TRUE(f != nullptr);
    if (f) {
        unsigned char header[8] = {0};
        size_t n = std::fread(header, 1, 8, f);
        std::fseek(f, 0, SEEK_END);
        const long sz = std::ftell(f);
        std::fclose(f);
        CHECK_EQ(n, size_t(8));
        const unsigned char sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
        bool sigOk = true;
        for (int i = 0; i < 8; ++i) if (header[i] != sig[i]) sigOk = false;
        CHECK_TRUE(sigOk);
        CHECK_TRUE(sz > 256 * 256 * 3); // 含完整 RGB 数据
    }
    std::remove(path.c_str());
}


TEST_CASE("riverworld/vegetation deterministic ecological scatter stays out of water and respects tree line") {
    using namespace riverworld::terrain;
    TerrainParams tp = TerrainParams::makeDefault();
    tp.worldSize = 2048.0f;
    tp.cellSize = 12.0f;
    TerrainMap map = generateTerrain(tp);
    VegetationParams vp = VegetationParams::makeDefault();
    vp.spacing = 14.0f;
    VegetationField a = generateVegetation(map, vp);
    VegetationField b = generateVegetation(map, vp);

    CHECK_EQ(a.points.size(), b.points.size());
    CHECK_TRUE(a.points.size() > 100);
    CHECK_TRUE(a.counts[0] > 0);
    CHECK_TRUE(a.counts[1] > 0);
    CHECK_TRUE(a.counts[2] > 0);
    CHECK_TRUE(a.counts[3] > 0);
    CHECK_EQ(a.counts[0] + a.counts[1] + a.counts[2] + a.counts[3], a.points.size());
    for (size_t i = 0; i < a.points.size(); ++i) {
        const auto& p = a.points[i];
        const auto& q = b.points[i];
        CHECK_EQ(p.x, q.x);
        CHECK_EQ(p.y, q.y);
        CHECK_EQ(p.z, q.z);
        CHECK_EQ(p.scale, q.scale);
        CHECK_TRUE(p.kind == q.kind);
        CHECK_TRUE(p.y >= map.params.waterLevel + 0.42f);
        CHECK_TRUE(p.scale > 0.0f);
        if (p.kind == VegetationKind::Broadleaf || p.kind == VegetationKind::Pine) {
            CHECK_TRUE(p.y < map.params.waterLevel + vp.treeLine);
        }
    }
    VegetationParams none = vp;
    none.density = 0.0f;
    CHECK_TRUE(generateVegetation(map, none).points.empty());
}


TEST_CASE("riverworld/village plan has ten road-facing homes and clears only settlement footprints") {
    using namespace riverworld::terrain;
    using namespace riverworld::village;
    TerrainParams tp = TerrainParams::makeDefault();
    tp.worldSize = 2048.0f;
    tp.cellSize = 12.0f;
    TerrainMap map = generateTerrain(tp);
    VillagePlan plan = generateVillagePlan(map);
    VillagePlan same = generateVillagePlan(map);
    CHECK_EQ(plan.houses.size(), size_t(10));
    CHECK_EQ(plan.roads.size(), size_t(96));
    CHECK_EQ(plan.fields.size(), size_t(2));
    CHECK_TRUE(map.riverDistanceFastAt(plan.bridgeX, plan.bridgeZ) < 12.0f);
    CHECK_TRUE(plan.clearsVegetationAt(plan.bridgeX, plan.bridgeZ));
    CHECK_FALSE(plan.clearsVegetationAt(plan.centerX + 900.0f, plan.centerZ + 900.0f));

    for (size_t i = 0; i < plan.houses.size(); ++i) {
        const auto& h = plan.houses[i];
        CHECK_EQ(h.x, same.houses[i].x);
        CHECK_EQ(h.y, same.houses[i].y);
        CHECK_EQ(h.z, same.houses[i].z);
        CHECK_TRUE(h.y > map.params.waterLevel);
        CHECK_TRUE(std::abs(h.roadX - h.x) > 20.0f); // 房屋与道路之间留出门前空间
        CHECK_TRUE(plan.clearsVegetationAt(h.x, h.z));
    }
    const auto& road = plan.roads.front();
    CHECK_TRUE(plan.clearsVegetationAt((road.x0 + road.x1) * 0.5f, (road.z0 + road.z1) * 0.5f));

    VegetationParams vp = VegetationParams::makeDefault();
    vp.spacing = 20.0f;
    VegetationField vegetation = generateVegetation(map, vp);
    const size_t before = vegetation.points.size();
    clearVillageVegetation(plan, vegetation);
    CHECK_TRUE(vegetation.points.size() < before);
    CHECK_EQ(vegetation.counts[0] + vegetation.counts[1] + vegetation.counts[2] + vegetation.counts[3], vegetation.points.size());
    for (const auto& p : vegetation.points) CHECK_FALSE(plan.clearsVegetationAt(p.x, p.z));
}


TEST_CASE("riverworld/history market evolution preserves village identity and frozen JSON roundtrip") {
    using namespace riverworld::terrain;
    using namespace riverworld::village;
    TerrainParams tp = TerrainParams::makeDefault();
    tp.worldSize = 2048.0f;
    tp.cellSize = 12.0f;
    TerrainMap map = generateTerrain(tp);
    VillagePlan village = generateVillagePlan(map);
    VillagePlan town = generateMarketTownPlan(village, map);
    CHECK_EQ(town.stage, 2);
    CHECK_EQ(town.houses.size(), size_t(18));
    CHECK_EQ(town.fields.size(), size_t(2));
    CHECK_EQ(town.marketStalls.size(), size_t(4));
    CHECK_TRUE(town.historyEvents.size() > village.historyEvents.size());
    CHECK_EQ(town.houses[2].usage, "杂货铺");
    CHECK_EQ(town.houses[6].usage, "木工坊");
    for (size_t i = 0; i < village.houses.size(); ++i) {
        CHECK_EQ(town.houses[i].id, village.houses[i].id);
        CHECK_EQ(town.houses[i].x, village.houses[i].x);
        CHECK_EQ(town.houses[i].y, village.houses[i].y);
        CHECK_EQ(town.houses[i].z, village.houses[i].z);
        CHECK_EQ(town.houses[i].builtStage, 1);
    }
    CHECK_TRUE(town.houses[10].builtStage == 2);
    CHECK_TRUE(town.fields[0].x != village.fields[0].x);
    bool sawGravel = false, sawDirt = false;
    for (const auto& r : town.roads) {
        if (r.surface == RoadSurface::Gravel) sawGravel = true;
        if (r.surface == RoadSurface::Dirt) sawDirt = true;
    }
    CHECK_TRUE(sawGravel);
    CHECK_TRUE(sawDirt);

    gamejson::Value encoded = villagePlanToJson(town);
    gamejson::Value decodedJson;
    std::string error;
    CHECK_TRUE(gamejson::Value::parse(encoded.dump(2), decodedJson, &error));
    VillagePlan decoded = villagePlanFromJson(decodedJson);
    CHECK_EQ(decoded.stageName, town.stageName);
    CHECK_EQ(decoded.houses.size(), town.houses.size());
    CHECK_EQ(decoded.roads.size(), town.roads.size());
    CHECK_EQ(decoded.fields.size(), town.fields.size());
    CHECK_EQ(decoded.marketStalls.size(), town.marketStalls.size());
    CHECK_EQ(decoded.historyEvents.size(), town.historyEvents.size());
    for (size_t i = 0; i < town.houses.size(); ++i) {
        CHECK_EQ(decoded.houses[i].id, town.houses[i].id);
        CHECK_EQ(decoded.houses[i].x, town.houses[i].x);
        CHECK_EQ(decoded.houses[i].usage, town.houses[i].usage);
    }

    const std::string dir = "test_settlement_history";
    std::filesystem::remove_all(dir);
    VillagePlan city = generateRiverCityPlan(town, map);
    exportSettlementHistory(dir, map, village, town, city);
    CHECK_TRUE(std::filesystem::file_size(dir + "/stage_0_natural.json") > 100);
    VillagePlan loadedVillage = loadVillagePlanJson(dir + "/stage_1_village.json");
    VillagePlan loadedTown = loadVillagePlanJson(dir + "/stage_2_market_town.json");
    VillagePlan loadedCity = loadVillagePlanJson(dir + "/stage_3_river_city.json");
    CHECK_EQ(loadedVillage.houses.size(), size_t(10));
    CHECK_EQ(loadedTown.houses.size(), size_t(18));
    CHECK_EQ(loadedCity.houses.size(), size_t(200));
    CHECK_EQ(loadedCity.roads.size(), size_t(456));
    CHECK_EQ(loadedCity.marketStalls.size(), size_t(28));
    CHECK_TRUE(loadedCity.bridgeKind == BridgeKind::Wood);
    CHECK_EQ(loadedCity.bridgeId, "bridge_1");
    CHECK_EQ(loadedCity.additionalBridges.size(), size_t(1));
    CHECK_TRUE(loadedCity.additionalBridges[0].kind == BridgeKind::Stone);
    CHECK_EQ(loadedCity.additionalBridges[0].id, "bridge_2");
    CHECK_THROWS_AS(loadVillagePlanJson(dir + "/missing.json"), std::runtime_error);
    std::filesystem::remove_all(dir);
}

TEST_CASE("riverworld/market town grows to two hundred households on a connected street grid") {
    using namespace riverworld::terrain;
    using namespace riverworld::village;
    TerrainParams tp = TerrainParams::makeDefault();
    tp.worldSize = 2048.0f;
    tp.cellSize = 12.0f;
    TerrainMap map = generateTerrain(tp);
    VillagePlan village = generateVillagePlan(map);
    VillagePlan town = generateMarketTownPlan(village, map);
    VillagePlan city = generateRiverCityPlan(town, map);
    VillagePlan sameCity = generateRiverCityPlan(town, map);

    CHECK_EQ(city.stage, 3);
    CHECK_EQ(city.stageName, "双岸集市镇");
    CHECK_EQ(city.houses.size(), size_t(200));
    CHECK_EQ(city.roads.size(), size_t(456)); // 96 老街 + 80 外环 + 16 横路 + 8 新桥引道 + 256 第二圈网格道路
    CHECK_EQ(city.fields.size(), size_t(2));
    CHECK_TRUE(city.bridgeKind == BridgeKind::Wood);
    CHECK_EQ(city.bridgeId, "bridge_1");
    CHECK_NEAR(city.bridgeWidth, 7.0f, 1e-5f);
    CHECK_EQ(city.additionalBridges.size(), size_t(1));
    const BridgeLot& stoneBridge = city.additionalBridges[0];
    CHECK_TRUE(stoneBridge.kind == BridgeKind::Stone);
    CHECK_EQ(stoneBridge.id, "bridge_2");
    CHECK_NEAR(stoneBridge.width, 9.5f, 1e-5f);
    CHECK_NEAR(stoneBridge.archRise, 3.2f, 1e-5f);
    CHECK_TRUE(stoneBridge.z != city.bridgeZ);
    CHECK_TRUE(city.clearsVegetationAt(stoneBridge.x, stoneBridge.z));
    CHECK_EQ(city.clearanceZones.size(), size_t(2));
    CHECK_EQ(city.clearanceZones[0].id, "urban_clear_west");
    CHECK_EQ(city.clearanceZones[1].id, "urban_clear_east");
    CHECK_TRUE(city.clearsVegetationAt(city.bridgeX - 300.0f, city.centerZ));
    CHECK_TRUE(city.clearsVegetationAt(city.bridgeX + 300.0f, city.centerZ));
    CHECK_FALSE(city.clearsVegetationAt(city.bridgeX + 700.0f, city.centerZ + 500.0f));
    CHECK_EQ(sameCity.houses.size(), city.houses.size());
    CHECK_EQ(sameCity.roads.size(), city.roads.size());

    for (size_t i = 0; i < town.houses.size(); ++i) {
        CHECK_EQ(city.houses[i].id, town.houses[i].id);
        CHECK_EQ(city.houses[i].x, town.houses[i].x);
        CHECK_EQ(city.houses[i].y, town.houses[i].y);
        CHECK_EQ(city.houses[i].z, town.houses[i].z);
        CHECK_EQ(city.houses[i].builtStage, town.houses[i].builtStage);
        CHECK_EQ(city.houses[i].usage, town.houses[i].usage);
    }
    for (size_t i = 0; i < town.roads.size(); ++i) {
        CHECK_EQ(city.roads[i].id, town.roads[i].id);
        CHECK_EQ(city.roads[i].x0, town.roads[i].x0);
        CHECK_EQ(city.roads[i].z0, town.roads[i].z0);
    }
    const std::array<const char*, 6> commercialUsages{"布庄", "客栈", "餐馆", "货行", "纸笔铺", "仓库"};
    for (const char* usage : commercialUsages) {
        const auto it = std::find_if(city.houses.begin() + 18, city.houses.end(),
                                     [&](const HouseLot& h) { return h.usage == usage; });
        CHECK_TRUE(it != city.houses.end());
    }
    for (const auto& h : city.houses) {
        CHECK_TRUE(h.usage != "学校");
        CHECK_TRUE(h.usage != "邮局");
        CHECK_TRUE(h.usage != "书店");
    }
    for (size_t i = 0; i < city.houses.size(); ++i) {
        CHECK_EQ(sameCity.houses[i].id, city.houses[i].id);
        CHECK_EQ(sameCity.houses[i].x, city.houses[i].x);
        CHECK_EQ(sameCity.houses[i].y, city.houses[i].y);
        CHECK_EQ(sameCity.houses[i].z, city.houses[i].z);
        CHECK_EQ(sameCity.houses[i].roadX, city.houses[i].roadX);
        CHECK_EQ(sameCity.houses[i].yawDeg, city.houses[i].yawDeg);
    }
    for (size_t i = 18; i < city.houses.size(); ++i) {
        CHECK_EQ(city.houses[i].builtStage, 3);
        CHECK_EQ(city.houses[i].id, "house_" + std::to_string(i + 1));
        CHECK_TRUE(city.clearsVegetationAt(city.houses[i].x, city.houses[i].z));
        CHECK_TRUE(city.clearsVegetationAt(city.houses[i].roadX, city.houses[i].roadZ));
    }
    CHECK_EQ(town.marketStalls.size(), size_t(4));
    CHECK_EQ(city.marketStalls.size(), size_t(28));
    std::set<std::string> marketGoods;
    for (size_t i = 0; i < city.marketStalls.size(); ++i) {
        const auto& stall = city.marketStalls[i];
        CHECK_EQ(stall.id, "stall_" + std::to_string(i + 1));
        CHECK_TRUE(city.clearsVegetationAt(stall.x, stall.z));
        marketGoods.insert(stall.goods);
        if (i < town.marketStalls.size()) {
            CHECK_EQ(stall.id, town.marketStalls[i].id);
            CHECK_EQ(stall.x, town.marketStalls[i].x);
            CHECK_EQ(stall.z, town.marketStalls[i].z);
            CHECK_EQ(stall.goods, town.marketStalls[i].goods);
        }
    }
    CHECK_TRUE(marketGoods.size() >= 7);
    CHECK_TRUE(city.fields[0].x < town.fields[0].x);
    CHECK_TRUE(city.fields[1].x > town.fields[1].x);
    CHECK_EQ(city.fields[0].id, town.fields[0].id);
    CHECK_EQ(city.fields[1].id, town.fields[1].id);

    int pavedCount = 0, dirtCount = 0, gravelCount = 0;
    for (const auto& r : city.roads) {
        if (r.surface == RoadSurface::Paved) ++pavedCount;
        if (r.surface == RoadSurface::Dirt) ++dirtCount;
        if (r.surface == RoadSurface::Gravel) ++gravelCount;
    }
    CHECK_EQ(pavedCount, 440);
    CHECK_EQ(dirtCount, 16); // 主街中心 480m 铺装，最外两端仍未铺装；新桥引道全部铺装
    CHECK_EQ(gravelCount, 0);

    gamejson::Value encoded = villagePlanToJson(city), decodedJson;
    std::string error;
    CHECK_TRUE(gamejson::Value::parse(encoded.dump(2), decodedJson, &error));
    VillagePlan decoded = villagePlanFromJson(decodedJson);
    CHECK_EQ(decoded.stage, city.stage);
    CHECK_EQ(decoded.houses.size(), city.houses.size());
    CHECK_EQ(decoded.roads.size(), city.roads.size());
    CHECK_EQ(decoded.marketStalls.size(), city.marketStalls.size());
    CHECK_EQ(decoded.clearanceZones.size(), city.clearanceZones.size());
    CHECK_EQ(decoded.historyEvents.size(), city.historyEvents.size());
    CHECK_TRUE(decoded.bridgeKind == BridgeKind::Wood);
    CHECK_EQ(decoded.bridgeId, city.bridgeId);
    CHECK_NEAR(decoded.bridgeWidth, city.bridgeWidth, 1e-5f);
    CHECK_EQ(decoded.additionalBridges.size(), size_t(1));
    CHECK_TRUE(decoded.additionalBridges[0].kind == BridgeKind::Stone);
    CHECK_EQ(decoded.additionalBridges[0].id, "bridge_2");
    CHECK_NEAR(decoded.additionalBridges[0].archRise, stoneBridge.archRise, 1e-5f);
    CHECK_EQ(decoded.additionalBridges[0].x, stoneBridge.x);
    CHECK_EQ(decoded.additionalBridges[0].z, stoneBridge.z);
    for (size_t i = 18; i < decoded.houses.size(); ++i) {
        CHECK_EQ(decoded.houses[i].id, city.houses[i].id);
        CHECK_EQ(decoded.houses[i].usage, city.houses[i].usage);
        CHECK_EQ(decoded.houses[i].builtStage, 3);
    }
    for (size_t i = 0; i < decoded.marketStalls.size(); ++i) {
        CHECK_EQ(decoded.marketStalls[i].id, city.marketStalls[i].id);
        CHECK_EQ(decoded.marketStalls[i].goods, city.marketStalls[i].goods);
        CHECK_EQ(decoded.marketStalls[i].x, city.marketStalls[i].x);
        CHECK_EQ(decoded.marketStalls[i].z, city.marketStalls[i].z);
    }
}


TEST_CASE("riverworld/terrain water depth field encodes depth, clamps and maps texel-center UV") {
    using namespace riverworld::terrain;
    TerrainMap m;
    m.params.cellSize = 8.0f;
    m.cols = 4; m.rows = 2;
    m.originX = -12.0f; m.originZ = -4.0f;
    // 覆盖岸上无水、齐平水面、1.0m、3.6m、0.35m 与超量程截断
    m.heights = {3.0f, 0.35f, -0.65f, -3.25f,
                  5.0f,  0.35f,  0.0f,  -9.65f};
    const WaterDepthField f = buildWaterDepthField(m, 0.35f, 6.0f);
    CHECK_EQ(f.width, 4);
    CHECK_EQ(f.height, 2);
    CHECK_EQ(f.rgba.size(), size_t(4 * 2 * 4));
    CHECK_EQ(f.rgba[0 * 4 + 0], 0); // 陆上无水（-3.0m）
    CHECK_EQ(f.rgba[1 * 4 + 0], 0); // 恰好齐平水面（+0.35m）
    CHECK_EQ(f.rgba[2 * 4 + 0], 43); // 水深 1.0m -> round(1/6*255)=43
    CHECK_EQ(f.rgba[3 * 4 + 0], 153); // 水深 3.6m -> round(3.6/6*255)=153
    CHECK_EQ(f.rgba[(4 + 1) * 4 + 0], 0); // 第 2 行第 2 列高程 0.35m，水深 0
    CHECK_EQ(f.rgba[(4 + 2) * 4 + 0], 15); // 水深 0.35m -> round(0.35/6*255)=15
    CHECK_EQ(f.rgba[(4 + 3) * 4 + 0], 255); // 水深 10m 截断到满量程
    CHECK_EQ(f.rgba[2 * 4 + 3], 255); // Alpha 恒不透明，水深全在 R 通道

    const Vec2f uv0 = waterDepthUvAtGrid(m, 0, 0);
    const Vec2f uv1 = waterDepthUvAtGrid(m, 3, 1);
    CHECK_NEAR(uv0.x, 0.5f / 4.0f, 1e-6f);
    CHECK_NEAR(uv0.z, 0.5f / 2.0f, 1e-6f);
    CHECK_NEAR(uv1.x, 3.5f / 4.0f, 1e-6f);
    CHECK_NEAR(uv1.z, 1.5f / 2.0f, 1e-6f);

    bool threwRange = false, threwSize = false, threwUv = false;
    try { (void)buildWaterDepthField(m, 0.35f, 0.0f); } catch (const std::invalid_argument&) { threwRange = true; }
    m.heights.pop_back();
    try { (void)buildWaterDepthField(m, 0.35f, 6.0f); } catch (const std::invalid_argument&) { threwSize = true; }
    try { (void)waterDepthUvAtGrid(m, 4, 0); } catch (const std::out_of_range&) { threwUv = true; }
    CHECK_TRUE(threwRange);
    CHECK_TRUE(threwSize);
    CHECK_TRUE(threwUv);
}
