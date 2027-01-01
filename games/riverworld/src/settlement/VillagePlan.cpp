#include "VillagePlan.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

namespace riverworld::village {
namespace {

    float riverCenterXAt(const terrain::TerrainMap& map, float z, float hintX) {
        // 村落位于干流河谷，距河缓存足以找中心线；以推荐城址为搜索中心避免全局扫描。
        float bestX = hintX, bestD = 1e30f;
        for (float x = hintX - 460.0f; x <= hintX + 460.0f; x += 4.0f) {
            const float d = map.riverDistanceFastAt(x, z);
            if (d < bestD) { bestD = d; bestX = x; }
        }
        return bestX;
    }

    float pointSegmentDistance(float x, float z, const RoadSegment& r) {
        const float vx = r.x1 - r.x0, vz = r.z1 - r.z0;
        const float len2 = vx * vx + vz * vz;
        float t = len2 > 1e-6f ? ((x - r.x0) * vx + (z - r.z0) * vz) / len2 : 0.0f;
        t = std::clamp(t, 0.0f, 1.0f);
        return std::hypot(x - (r.x0 + vx * t), z - (r.z0 + vz * t));
    }

} // namespace

VillagePlan generateVillagePlan(const terrain::TerrainMap& map) {
    VillagePlan plan;
    plan.centerX = map.recommendedSite.centerX;
    plan.centerZ = map.recommendedSite.centerZ;
    plan.bridgeX = riverCenterXAt(map, plan.centerZ, plan.centerX);
    plan.bridgeZ = plan.centerZ;
    plan.bridgeDeckY = map.params.waterLevel + 3.55f;

    // 两岸土路沿河道自然弯曲；木桥把两段道路接成一个可步行/驾驶的闭环。
    constexpr int kRoadSteps = 48;
    constexpr float kRoadStep = 12.0f;
    for (int bank : {-1, 1}) {
        for (int i = 0; i < kRoadSteps; ++i) {
            const float z0 = plan.centerZ + static_cast<float>(i - kRoadSteps / 2) * kRoadStep;
            const float z1 = z0 + kRoadStep;
            const float x0 = riverCenterXAt(map, z0, plan.centerX) + static_cast<float>(bank) * 54.0f;
            const float x1 = riverCenterXAt(map, z1, plan.centerX) + static_cast<float>(bank) * 54.0f;
            plan.roads.push_back({x0, z0, x1, z1, 5.5f, bank});
            plan.roads.back().id = "road_" + std::string(bank < 0 ? "west_" : "east_") + std::to_string(i);
        }
    }

    // 十户住宅：西岸六户、东岸四户，桥边留出公共河岸与集会空间。
    const std::array<float, 6> westZ{-240.0f, -170.0f, -95.0f, 78.0f, 148.0f, 222.0f};
    const std::array<float, 4> eastZ{-212.0f, -116.0f, 102.0f, 184.0f};
    int houseIndex = 0;
    auto addHouse = [&](int bank, float zOffset) {
        const float z = plan.centerZ + zOffset;
        const float riverX = riverCenterXAt(map, z, plan.centerX);
        const float scale = 0.90f + 0.08f * static_cast<float>(houseIndex % 4);
        HouseLot h;
        h.x = riverX + static_cast<float>(bank) * (105.0f + 12.0f * static_cast<float>(houseIndex % 2));
        h.z = z;
        h.roadX = riverX + static_cast<float>(bank) * 54.0f;
        h.roadZ = z;
        h.bank = bank;
        h.scale = scale;
        h.variant = houseIndex % 4;
        h.id = "house_" + std::to_string(houseIndex + 1);
        h.usage = "农舍";
        h.builtStage = 1;
        h.yawDeg = bank < 0 ? 90.0f : -90.0f; // 本地 +Z 门脸朝向道路
        float minH = 0.0f, maxH = 0.0f;
        map.minMaxHeightInRect(h.x - 5.0f * scale, h.z - 5.0f * scale,
                               h.x + 5.0f * scale, h.z + 5.0f * scale, minH, maxH);
        h.y = maxH + 0.18f; // 灰盒先做台基，不铲平整个村落
        plan.houses.push_back(h);
        ++houseIndex;
    };
    for (float z : westZ) addHouse(-1, z);
    for (float z : eastZ) addHouse(1, z);

    FieldLot westField;
    westField.x = riverCenterXAt(map, plan.centerZ - 18.0f, plan.centerX) - 178.0f;
    westField.z = plan.centerZ - 18.0f;
    westField.halfWidth = 22.0f;
    westField.halfLength = 32.0f;
    westField.id = "field_1";
    plan.fields.push_back(westField);

    FieldLot eastField;
    eastField.x = riverCenterXAt(map, plan.centerZ + 250.0f, plan.centerX) + 168.0f;
    eastField.z = plan.centerZ + 250.0f;
    eastField.halfWidth = 20.0f;
    eastField.halfLength = 28.0f;
    eastField.id = "field_2";
    plan.fields.push_back(eastField);
    plan.historyEvents = {"stage_0：自然河谷形成", "stage_1：沿土路与木桥形成十户临河村落",
                          "field_1 / field_2：村落保留两岸农田", "well_1：桥头井台成为公共中心"};
    return plan;
}

VillagePlan generateMarketTownPlan(const VillagePlan& village, const terrain::TerrainMap& map) {
    VillagePlan town = village; // 明确从冻结的 stage_1 演化，绝不重新随机生成村落
    town.stage = 2;
    town.stageName = "河畔集镇";
    for (auto& r : town.roads) {
        const float midZ = (r.z0 + r.z1) * 0.5f;
        if (std::abs(midZ - town.centerZ) <= 150.0f) {
            r.surface = RoadSurface::Gravel;
            r.width = 6.5f;
        }
    }
    if (town.houses.size() >= 7) {
        town.houses[2].usage = "杂货铺";
        town.houses[6].usage = "木工坊";
    }
    town.historyEvents.push_back("road_main：中心河段土路升级为碎石路并拓宽");
    town.historyEvents.push_back("house_3：农舍改为杂货铺；house_7：农舍改为木工坊");
    town.historyEvents.push_back("well_1：井台周边形成集市广场，木桥与原井保留");
    const float marketCx = town.bridgeX - 78.0f, marketCz = town.bridgeZ + 25.0f;
    const std::array<const char*, 4> firstGoods{"粮食", "果蔬", "杂货", "器具"};
    for (int i = 0; i < 4; ++i) {
        MarketStall stall;
        stall.x = marketCx + (i % 2 == 0 ? -13.0f : 13.0f);
        stall.z = marketCz + (i < 2 ? -11.0f : 11.0f);
        stall.goods = firstGoods[static_cast<size_t>(i)];
        stall.id = "stall_" + std::to_string(i + 1);
        town.marketStalls.push_back(stall);
    }

    const std::array<float, 4> newWest{-58.0f, -28.0f, 48.0f, 126.0f};
    const std::array<float, 4> newEast{-54.0f, -24.0f, 52.0f, 142.0f};
    const std::array<const char*, 8> usages{"茶馆", "住宅", "粮仓", "住宅", "诊所", "住宅", "铁匠铺", "住宅"};
    int index = 0;
    auto addTownHouse = [&](int bank, float zOffset) {
        const float z = town.centerZ + zOffset;
        const float riverX = riverCenterXAt(map, z, town.centerX);
        HouseLot h;
        h.x = riverX + static_cast<float>(bank) * 82.0f;
        h.z = z;
        h.roadX = riverX + static_cast<float>(bank) * 54.0f;
        h.roadZ = z;
        h.bank = bank;
        h.scale = 1.00f + 0.06f * static_cast<float>(index % 3);
        h.variant = index % 4;
        h.yawDeg = bank < 0 ? 90.0f : -90.0f;
        h.id = "house_" + std::to_string(town.houses.size() + 1);
        h.usage = usages[static_cast<size_t>(index)];
        h.builtStage = 2;
        float minH = 0.0f, maxH = 0.0f;
        map.minMaxHeightInRect(h.x - 5.0f * h.scale, h.z - 5.0f * h.scale,
                               h.x + 5.0f * h.scale, h.z + 5.0f * h.scale, minH, maxH);
        h.y = maxH + 0.18f;
        town.houses.push_back(h);
        ++index;
    };
    for (float z : newWest) addTownHouse(-1, z);
    for (float z : newEast) addTownHouse(1, z);
    town.historyEvents.push_back("house_11 ~ house_18：新增八户商铺与住宅，集镇扩至十八户");

    if (!town.fields.empty()) {
        town.fields[0].x -= 72.0f;
        town.fields[0].z -= 32.0f; // 集镇占用近村土地，西侧农田外迁而非直接消失
        town.historyEvents.push_back("field_1：西侧农田向外迁移；field_2：东侧农田继续保留");
    }
    return town;
}

VillagePlan generateRiverCityPlan(const VillagePlan& town, const terrain::TerrainMap& map) {
    VillagePlan city = town; // 保留 stage_1/2 的每一寸旧肌理，只叠加新的道路与地块
    city.stage = 3;
    city.stageName = "双岸集市镇";
    // bridge_1 始终保留原来的木桥；新增交通需求由另一选线的 bridge_2 承担。
    for (auto& r : city.roads) {
        const float midZ = (r.z0 + r.z1) * 0.5f;
        if (std::abs(midZ - city.centerZ) <= 240.0f) r.surface = RoadSurface::Paved;
    }
    BridgeLot stoneBridge;
    stoneBridge.z = city.centerZ + 120.0f;
    stoneBridge.x = riverCenterXAt(map, stoneBridge.z, city.centerX);
    stoneBridge.width = 9.5f;
    stoneBridge.deckY = city.bridgeDeckY;
    stoneBridge.archRise = 3.2f;
    stoneBridge.kind = BridgeKind::Stone;
    stoneBridge.id = "bridge_2";
    city.additionalBridges.push_back(stoneBridge);
    city.historyEvents.push_back("road_main：双岸主街铺装化；bridge_1：旧木桥继续通行；bridge_2：北侧新选线建设石拱桥");

    // 两侧外环路：沿河道第二排建筑形成真正的双街结构，不把新楼随机撒进森林。
    constexpr int kOuterSteps = 40;
    for (int bank : {-1, 1}) {
        for (int i = 0; i < kOuterSteps; ++i) {
            const float z0 = city.centerZ + static_cast<float>(i - kOuterSteps / 2) * 12.0f;
            const float z1 = z0 + 12.0f;
            const float x0 = riverCenterXAt(map, z0, city.centerX) + static_cast<float>(bank) * 130.0f;
            const float x1 = riverCenterXAt(map, z1, city.centerX) + static_cast<float>(bank) * 130.0f;
            RoadSegment r{x0, z0, x1, z1, 6.5f, bank, RoadSurface::Paved};
            r.id = "road_stage3_outer_" + std::string(bank < 0 ? "west_" : "east_") + std::to_string(i);
            city.roads.push_back(r);
        }
        // 两条横向支路把外环路与老街连起来。
        for (int which = 0; which < 2; ++which) {
            const float z = city.centerZ + (which == 0 ? -72.0f : 72.0f);
            const float riverX = riverCenterXAt(map, z, city.centerX);
            for (int i = 0; i < 4; ++i) {
                const float t0 = static_cast<float>(i) / 4.0f, t1 = static_cast<float>(i + 1) / 4.0f;
                const float inner = riverX + static_cast<float>(bank) * 54.0f;
                const float outer = riverX + static_cast<float>(bank) * 130.0f;
                RoadSegment r{inner + (outer - inner) * t0, z, inner + (outer - inner) * t1, z,
                              5.5f, bank, RoadSurface::Paved};
                r.id = "road_stage3_cross_" + std::to_string(bank) + "_" + std::to_string(which) + "_" + std::to_string(i);
                city.roads.push_back(r);
            }
        }
        // 新石拱桥自己的两岸引道，接到外环路；旧木桥不拆、不改线。
        for (int i = 0; i < 4; ++i) {
            const float t0 = static_cast<float>(i) / 4.0f, t1 = static_cast<float>(i + 1) / 4.0f;
            const float inner = stoneBridge.x + static_cast<float>(bank) * 54.0f;
            const float outer = stoneBridge.x + static_cast<float>(bank) * 130.0f;
            RoadSegment r{inner + (outer - inner) * t0, stoneBridge.z,
                          inner + (outer - inner) * t1, stoneBridge.z, 9.0f, bank, RoadSurface::Paved};
            r.id = "road_stage3_bridge2_" + std::to_string(bank) + "_" + std::to_string(i);
            city.roads.push_back(r);
        }
    }

    // 第二圈纵向干道与五组横街形成网格。旧路保留，交叉处只做延长，不重复铺同一路段。
    const std::array<float, 2> gridLongOffsets{194.0f, 258.0f};
    const std::array<float, 5> gridCrossZ{-144.0f, -72.0f, 0.0f, 72.0f, 144.0f};
    for (int bank : {-1, 1}) {
        for (float offset : gridLongOffsets) {
            for (int i = 0; i < 48; ++i) {
                const float z0 = city.centerZ + static_cast<float>(i - 24) * 12.0f;
                const float z1 = z0 + 12.0f;
                RoadSegment r{riverCenterXAt(map, z0, city.centerX) + static_cast<float>(bank) * offset, z0,
                              riverCenterXAt(map, z1, city.centerX) + static_cast<float>(bank) * offset, z1,
                              6.5f, bank, RoadSurface::Paved};
                r.id = "road_stage3_grid_long_" + std::to_string(bank) + "_" + std::to_string(static_cast<int>(offset)) + "_" + std::to_string(i);
                city.roads.push_back(r);
            }
        }
        for (float zOffset : gridCrossZ) {
            const bool oldConnector = std::abs(std::abs(zOffset) - 72.0f) < 0.1f;
            const float startOffset = oldConnector ? 130.0f : 54.0f;
            constexpr float endOffset = 258.0f;
            const int segments = oldConnector ? 4 : 8;
            const float z = city.centerZ + zOffset;
            const float riverX = riverCenterXAt(map, z, city.centerX);
            for (int i = 0; i < segments; ++i) {
                const float a = startOffset + (endOffset - startOffset) * static_cast<float>(i) / segments;
                const float b = startOffset + (endOffset - startOffset) * static_cast<float>(i + 1) / segments;
                RoadSegment r{riverX + static_cast<float>(bank) * a, z,
                              riverX + static_cast<float>(bank) * b, z,
                              5.5f, bank, RoadSurface::Paved};
                r.id = "road_stage3_grid_cross_" + std::to_string(bank) + "_" + std::to_string(static_cast<int>(zOffset)) + "_" + std::to_string(i);
                city.roads.push_back(r);
            }
        }
    }
    city.historyEvents.push_back("road_stage3_grid：两岸新增第二圈纵路与五组横街，老街、外环与桥头引道连成网格");

    if (city.fields.size() >= 2) {
        city.fields[0].x -= 160.0f; city.fields[0].z -= 70.0f;
        city.fields[1].x += 130.0f; city.fields[1].z += 60.0f;
        city.historyEvents.push_back("field_1 / field_2：建设区扩张，农田继续向城外迁移，旧村中心保持连续");
    }

    auto appendMarketHouse = [&](int bank, float zOffset, float roadOffset, float buildingOffset,
                                 const char* usage, float scale) {
        const float z = city.centerZ + zOffset;
        const float riverX = riverCenterXAt(map, z, city.centerX);
        HouseLot h;
        h.x = riverX + static_cast<float>(bank) * buildingOffset;
        h.z = z;
        h.roadX = riverX + static_cast<float>(bank) * roadOffset;
        h.roadZ = z;
        h.bank = bank;
        h.scale = scale;
        h.variant = static_cast<int>(city.houses.size() % 4);
        h.yawDeg = static_cast<float>(bank) * (roadOffset - buildingOffset) > 0.0f ? 90.0f : -90.0f;
        h.id = "house_" + std::to_string(city.houses.size() + 1);
        h.usage = usage;
        h.builtStage = 3;
        float minH = 0.0f, maxH = 0.0f;
        map.minMaxHeightInRect(h.x - 5.0f * h.scale, h.z - 5.0f * h.scale,
                               h.x + 5.0f * h.scale, h.z + 5.0f * h.scale, minH, maxH);
        h.y = maxH + 0.18f;
        city.houses.push_back(h);
    };

    // 外街第一排：商户、客栈和住宅混居，不提前引入学校、邮局等后期公共设施。
    const std::array<float, 6> zOffsets{-182.0f, -88.0f, 18.0f, 88.0f, 172.0f, 238.0f};
    const std::array<const char*, 12> usages{"布庄", "客栈", "住宅", "餐馆", "住宅", "住宅",
                                             "货行", "纸笔铺", "住宅", "仓库", "住宅", "住宅"};
    int usageIndex = 0;
    for (int bank : {-1, 1}) {
        for (float zOffset : zOffsets) {
            appendMarketHouse(bank, zOffset, 130.0f, 156.0f, usages[static_cast<size_t>(usageIndex)],
                              1.02f + 0.06f * static_cast<float>(usageIndex % 3));
            ++usageIndex;
        }
    }

    // 外街填充十二户，让两条市街连续起来，而不是只摆六栋孤立房屋。
    const std::array<float, 6> infillZ{-222.0f, -138.0f, -42.0f, 54.0f, 132.0f, 210.0f};
    const std::array<const char*, 12> infillUsages{"布庄", "住宅", "货行", "住宅", "餐馆", "住宅",
                                                   "纸笔铺", "住宅", "仓库", "住宅", "杂货铺", "住宅"};
    usageIndex = 0;
    for (int bank : {-1, 1}) {
        for (float zOffset : infillZ) {
            appendMarketHouse(bank, zOffset, 130.0f, 156.0f,
                              infillUsages[static_cast<size_t>(usageIndex)],
                              0.96f + 0.08f * static_cast<float>(usageIndex % 4));
            ++usageIndex;
        }
    }

    // 老市街内圈补八户，店铺与住宅交错，保留 stage_1/2 的旧地块。
    const std::array<float, 4> innerZ{-156.0f, -6.0f, 116.0f, 204.0f};
    const std::array<const char*, 8> innerUsages{"住宅", "杂货铺", "住宅", "布庄",
                                                 "住宅", "餐馆", "住宅", "货行"};
    usageIndex = 0;
    for (int bank : {-1, 1}) {
        for (float zOffset : innerZ) {
            appendMarketHouse(bank, zOffset, 54.0f, 106.0f,
                              innerUsages[static_cast<size_t>(usageIndex)],
                              0.92f + 0.06f * static_cast<float>(usageIndex % 3));
            ++usageIndex;
        }
    }
    city.historyEvents.push_back("road_stage3_outer：两岸外环路与横向支路建成；house_19 ~ house_50：新增三十二户商铺与住宅，形成五十户集市镇");

    // 把街区的两侧沿路面铺满。候选点固定遍历，旧房、广场、农田和桥头净空优先，冲突地块宁可留空也不叠楼。
    constexpr size_t kTargetHouses = 200;
    const std::array<float, 4> blockX{54.0f, 130.0f, 194.0f, 258.0f};
    const std::array<float, 5> blockZ{-144.0f, -72.0f, 0.0f, 72.0f, 144.0f};
    const std::array<float, 4> lotZ{10.0f, 26.0f, 44.0f, 60.0f};
    const std::array<const char*, 10> denseUsages{
        "住宅", "住宅", "杂货铺", "住宅", "餐馆", "住宅", "住宅", "布庄", "住宅", "货行"};
    auto tryAppendDenseHouse = [&](int bank, float zOffset, float roadOffset, float buildingOffset) {
        if (city.houses.size() >= kTargetHouses) return;
        const float scale = 0.92f + 0.06f * static_cast<float>(city.houses.size() % 4);
        const float z = city.centerZ + zOffset;
        const float x = riverCenterXAt(map, z, city.centerX) + static_cast<float>(bank) * buildingOffset;
        for (const auto& old : city.houses) {
            const float clearance = 5.8f * (scale + old.scale);
            if (std::abs(x - old.x) < clearance && std::abs(z - old.z) < clearance) return;
        }
        if (bank < 0 && std::abs(x - (city.bridgeX - 78.0f)) <= 38.0f + 5.0f * scale &&
            std::abs(z - (city.bridgeZ + 25.0f)) <= 32.0f + 5.0f * scale) return;
        for (const auto& f : city.fields) {
            if (std::abs(x - f.x) <= f.halfWidth + 7.0f * scale &&
                std::abs(z - f.z) <= f.halfLength + 7.0f * scale) return;
        }
        for (const auto& b : city.additionalBridges) {
            if (std::abs(x - b.x) <= 130.0f + 7.0f * scale &&
                std::abs(z - b.z) <= b.width * 0.5f + 7.0f * scale) return;
        }
        // 横街两侧保留建筑退界；纵路由 buildingOffset 与 roadOffset 的间距保证。
        for (float cross : gridCrossZ) {
            if (std::abs(zOffset - cross) < 6.0f * scale + 3.0f) return;
        }
        const size_t usageIndex = (city.houses.size() - 50) % denseUsages.size();
        appendMarketHouse(bank, zOffset, roadOffset, buildingOffset,
                          denseUsages[usageIndex], scale);
    };
    for (int bank : {-1, 1}) {
        for (size_t col = 0; col + 1 < blockX.size(); ++col) {
            for (size_t row = 0; row + 1 < blockZ.size(); ++row) {
                for (int side : {0, 1}) {
                    const float roadOffset = side == 0 ? blockX[col] : blockX[col + 1];
                    const float buildingOffset = side == 0 ? blockX[col] + 24.0f : blockX[col + 1] - 24.0f;
                    for (float dz : lotZ) tryAppendDenseHouse(bank, blockZ[row] + dz, roadOffset, buildingOffset);
                }
            }
        }
    }
    // 旧房占用的地块可能较多；沿最外圈再补后排，仍必须达到两百户，不能静默交付半成品。
    for (int bank : {-1, 1}) {
        for (int i = 0; i < 30; ++i) {
            tryAppendDenseHouse(bank, -232.0f + static_cast<float>(i) * 16.0f, 258.0f, 282.0f);
        }
    }
    if (city.houses.size() != kTargetHouses) {
        throw std::runtime_error("第三阶段街区地块不足：需要 200 户，实际 " + std::to_string(city.houses.size()));
    }
    city.historyEvents.push_back("house_51 ~ house_200：街区沿街填充至两百户，商铺与住宅混居，新增后排仍面向道路");
    city.clearanceZones = {
        {city.bridgeX - 480.0f, city.bridgeX - 34.0f,
         city.centerZ - 292.0f, city.centerZ + 292.0f, "urban_clear_west"},
        {city.bridgeX + 34.0f, city.bridgeX + 480.0f,
         city.centerZ - 292.0f, city.centerZ + 292.0f, "urban_clear_east"}};
    city.historyEvents.push_back("urban_clear_west / urban_clear_east：两岸建设区集中清林，外围山林与河岸保留");

    // 老井集市保留原四摊，在外圈新增十摊；两排沿老街摊位形成农产品与手工业专业市街。
    const float marketCx = city.bridgeX - 78.0f, marketCz = city.bridgeZ + 25.0f;
    const std::array<float, 5> squareX{-24.0f, -12.0f, 0.0f, 12.0f, 24.0f};
    const std::array<const char*, 5> squareGoods{"粮食", "果蔬", "布匹", "器具", "杂货"};
    for (float side : {-1.0f, 1.0f}) {
        for (size_t i = 0; i < squareX.size(); ++i) {
            MarketStall stall;
            stall.x = marketCx + squareX[i];
            stall.z = marketCz + side * 17.0f;
            stall.goods = squareGoods[i];
            stall.id = "stall_" + std::to_string(city.marketStalls.size() + 1);
            city.marketStalls.push_back(stall);
        }
    }
    const std::array<float, 7> streetZ{-160.0f, -132.0f, -104.0f, -36.0f, 36.0f, 104.0f, 160.0f};
    const std::array<const char*, 7> westGoods{"粮食", "果蔬", "木材", "粮食", "果蔬", "布匹", "杂货"};
    const std::array<const char*, 7> eastGoods{"铁器", "木器", "布匹", "杂货", "纸笔", "器具", "杂货"};
    for (int bank : {-1, 1}) {
        for (size_t i = 0; i < streetZ.size(); ++i) {
            const float z = city.centerZ + streetZ[i];
            MarketStall stall;
            stall.x = riverCenterXAt(map, z, city.centerX) + static_cast<float>(bank) * 44.0f;
            stall.z = z;
            stall.goods = bank < 0 ? westGoods[i] : eastGoods[i];
            stall.id = "stall_" + std::to_string(city.marketStalls.size() + 1);
            city.marketStalls.push_back(stall);
        }
    }
    city.historyEvents.push_back("market_1：井边老集市扩建；stall_5 ~ stall_28：新增二十四摊，西岸形成农产品市街、东岸形成手工业与杂货市街");

    return city;
}

bool VillagePlan::clearsVegetationAt(float x, float z) const {
    for (const auto& zone : clearanceZones) {
        if (x >= zone.minX && x <= zone.maxX && z >= zone.minZ && z <= zone.maxZ) return true;
    }
    if (std::abs(x - bridgeX) <= bridgeHalfLength + 4.0f &&
        std::abs(z - bridgeZ) <= bridgeWidth * 0.5f + 3.0f) return true;
    if (stage >= 2) {
        const float halfX = stage >= 3 ? 36.0f : 26.0f;
        const float halfZ = stage >= 3 ? 30.0f : 22.0f;
        if (std::abs(x - (bridgeX - 78.0f)) <= halfX &&
            std::abs(z - (bridgeZ + 25.0f)) <= halfZ) return true;
    }
    for (const auto& r : roads) {
        if (pointSegmentDistance(x, z, r) <= r.width * 0.5f + 2.2f) return true;
    }
    for (const auto& h : houses) {
        const float radius = 7.0f * h.scale;
        if (std::abs(x - h.x) <= radius && std::abs(z - h.z) <= radius) return true;
        // 门前连接土路的小径也清植被。
        RoadSegment path{h.x, h.z, h.roadX, h.roadZ, 2.0f, h.bank};
        if (pointSegmentDistance(x, z, path) <= 2.2f) return true;
    }
    for (const auto& f : fields) {
        if (std::abs(x - f.x) <= f.halfWidth + 2.0f && std::abs(z - f.z) <= f.halfLength + 2.0f) return true;
    }
    for (const auto& b : additionalBridges) {
        if (std::abs(x - b.x) <= b.halfLength + 4.0f &&
            std::abs(z - b.z) <= b.width * 0.5f + 3.0f) return true;
    }
    for (const auto& s : marketStalls) {
        if (std::abs(x - s.x) <= 3.2f && std::abs(z - s.z) <= 2.4f) return true;
    }
    return false;
}

void clearVillageVegetation(const VillagePlan& plan, terrain::VegetationField& vegetation) {
    auto& points = vegetation.points;
    points.erase(std::remove_if(points.begin(), points.end(), [&](const terrain::VegetationPoint& p) {
        return plan.clearsVegetationAt(p.x, p.z);
    }), points.end());
    vegetation.counts.fill(0);
    for (const auto& p : points) ++vegetation.counts[static_cast<size_t>(p.kind)];
}

} // namespace riverworld::village
