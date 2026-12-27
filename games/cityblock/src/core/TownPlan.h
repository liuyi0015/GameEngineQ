#pragma once

#include <string>
#include <vector>

#include "CityWorldGen.h"

namespace city {

// 手工固定城区的植被点位（kind：0 圆冠阔叶、1 尖塔松、2 银杏高椭圆冠、3 层叠枫/花树冠）
struct TreeDef {
    float x = 0.0f, z = 0.0f, scale = 1.0f;
    float r = 0.3f, g = 0.5f, b = 0.25f;
    int kind = 0;
};

struct LampDef { float x = 0.0f, z = 0.0f; float scale = 1.0f; };
struct FountainDef { float x = 0.0f, z = 0.0f, radius = 5.5f; };
struct ClockTowerDef { float x = 0.0f, z = 0.0f, height = 26.0f; };
struct UmbrellaDef { float x = 0.0f, z = 0.0f, radius = 1.9f; float r = 0.9f, g = 0.4f, b = 0.3f; };

// 纯空间分桶（25 个互不重叠矩形铺满 [-233,233]^2）：只做碰撞/室内开关的分组容器，不代表世界边界重复生成
struct TownSector {
    int sx = 0, sz = 0;
    float minX = 0, maxX = 0, minZ = 0, maxZ = 0;
    std::vector<BuildingInstance> buildings;
    std::vector<PropSpawn> props;
};

struct CuratedTownPlan {
    std::vector<TownSector> sectors;
    std::vector<BuildingInstance> buildings; // 全部手工楼栋扁平表（与 sectors 内容一致，便于测试与遍历）
    std::vector<PropSpawn> props;            // 可撞飞纸箱/垃圾桶
    std::vector<TreeDef> trees;
    std::vector<LampDef> lamps;              // 街灯与庭院灯（带暖色自发光灯头）
    std::vector<ColoredBox> decorBoxes;      // 静态园林/广场/花床/长椅/树池/护栏等不透明盒（乘素色贴图）
    std::vector<ColoredBox> glowBoxes;       // 小灯笼/串灯灯泡/招牌灯条等自发光盒
    std::vector<FountainDef> fountains;
    std::vector<ClockTowerDef> clockTowers;
    std::vector<UmbrellaDef> umbrellas;
    std::vector<AABB> siteObstacles;         // 喷泉池/钟楼底座等额外碰撞轮廓（车与步行共用）
    std::vector<Vec2> roadWaypoints;         // 落在城区沥青车道上的固定快递取送点
};

// 生成手工固定城「夕坂」：道路仍在 k*112 上（与地面高度公式一致），可驾驶范围 [-228,228]^2，4×4 个主题街区、158 栋手工摆放的不重复楼型。
// 纯确定性函数：每次调用返回完全一致的结果，不随玩家位置增减或重掷。
CuratedTownPlan generateCuratedTown();

// 按所在街区返回手工片区中文名（HUD 位置行用）
const char* curatedDistrictName(float x, float z);

} // namespace city
