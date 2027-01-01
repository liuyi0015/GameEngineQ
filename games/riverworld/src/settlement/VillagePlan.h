#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "../terrain/TerrainMap.h"
#include "../terrain/Vegetation.h"

namespace riverworld::village {

    enum class RoadSurface : int { Dirt = 0, Gravel = 1, Paved = 2 };

    struct RoadSegment {
        float x0 = 0.0f, z0 = 0.0f, x1 = 0.0f, z1 = 0.0f;
        float width = 5.5f;
        int bank = -1; // -1 西岸，+1 东岸
        RoadSurface surface = RoadSurface::Dirt;
        std::string id;
    };

    struct HouseLot {
        float x = 0.0f, y = 0.0f, z = 0.0f;
        float roadX = 0.0f, roadZ = 0.0f;
        float yawDeg = 0.0f;
        float scale = 1.0f;
        int variant = 0;
        int bank = -1;
        std::string id;                 // 跨时代稳定 ID，历史展览靠它追踪同一栋建筑
        std::string usage = "农舍";
        int builtStage = 1;
    };

    struct FieldLot {
        float x = 0.0f, z = 0.0f;
        float halfWidth = 20.0f, halfLength = 30.0f;
        std::string id;
    };

    struct MarketStall {
        float x = 0.0f, z = 0.0f;
        std::string goods = "杂货";
        std::string id;
    };

    struct ClearZone {
        float minX = 0.0f, maxX = 0.0f, minZ = 0.0f, maxZ = 0.0f;
        std::string id;
    };

    enum class BridgeKind : int { Wood = 0, Stone = 1 };

    struct BridgeLot {
        float x = 0.0f, z = 0.0f;
        float halfLength = 62.0f, width = 7.0f, deckY = 3.55f;
        float archRise = 0.0f;
        BridgeKind kind = BridgeKind::Wood;
        std::string id;
    };

    // 人工规则确定的临河村落灰盒：道路与地块是可测试的纯数据，渲染与碰撞以后共用。
    struct VillagePlan {
        int stage = 1;
        std::string stageName = "临河村落";
        float centerX = 0.0f, centerZ = 0.0f;
        float bridgeX = 0.0f, bridgeZ = 0.0f;
        float bridgeHalfLength = 62.0f, bridgeWidth = 7.0f, bridgeDeckY = 3.55f;
        BridgeKind bridgeKind = BridgeKind::Wood;
        std::string bridgeId = "bridge_1";
        std::vector<BridgeLot> additionalBridges; // 旧城继续用老桥，城市扩张可在其他选线增建新桥
        std::vector<RoadSegment> roads;
        std::vector<HouseLot> houses;
        std::vector<FieldLot> fields;
        std::vector<MarketStall> marketStalls;
        std::vector<ClearZone> clearanceZones;
        std::vector<std::string> historyEvents;

        bool clearsVegetationAt(float x, float z) const;
    };

    VillagePlan generateVillagePlan(const terrain::TerrainMap& map);
    VillagePlan generateMarketTownPlan(const VillagePlan& village, const terrain::TerrainMap& map);
    VillagePlan generateRiverCityPlan(const VillagePlan& town, const terrain::TerrainMap& map);
    void clearVillageVegetation(const VillagePlan& plan, terrain::VegetationField& vegetation);

} // namespace riverworld::village
