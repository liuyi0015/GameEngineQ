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

// 纯空间分桶（(N+1)^2 个互不重叠矩形铺满全城，N=每边街区数）：只做碰撞/室内开关的分组容器，不代表世界边界重复生成
struct TownSector {
    int sx = 0, sz = 0;
    float minX = 0, maxX = 0, minZ = 0, maxZ = 0;
    bool generated = true; // 流式骨架为 false；首次进入加载半径时填充下方资源
    std::vector<BuildingInstance> buildings;
    std::vector<PropSpawn> props;
    // 本分桶内的街区资源（按中心点归属，供分街区外观网格/激活使用）
    std::vector<TreeDef> trees;
    std::vector<LampDef> lamps;
    std::vector<ColoredBox> decorBoxes;
    std::vector<ColoredBox> glowBoxes;
    std::vector<FountainDef> fountains;
    std::vector<ClockTowerDef> clockTowers;
    std::vector<UmbrellaDef> umbrellas;
    std::vector<AABB> siteObstacles;
};

struct CuratedTownPlan {
    std::vector<TownSector> sectors;
    std::vector<BuildingInstance> buildings; // 全城接口的楼栋扁平表；流式骨架中为空，已生成数据只存于 sectors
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

// 生成手工固定城「夕坂」：道路仍在 k*112 上（与地面高度公式一致），规模由 citycfg::TOWN_GRID_BLOCKS 决定（4/24/64/256）。
// 中心 4×4 为原版手工主题街区；大规模时外围街区循环套用 16 个手工模板（楼内为 BuildingKind 程序化模板，不做单独设计）。
// 纯确定性函数：每次调用返回完全一致的结果，不随玩家位置增减或重掷。
// shellOnly=true：所有楼只生成外壳数据（省室内内存），外观网格不变；走近后用 buildingSpecFromInstance 重建完整楼
CuratedTownPlan generateCuratedTown(bool shellOnly = false);

// 流式模式：骨架只含全区分桶边界与轻量快递道路点，楼栋/植被/道具均为空。
CuratedTownPlan generateCuratedTownStreaming();
// 独立生成一个分桶；相邻 1~4 个街区模板生成后按边界裁剪，seed/UID 与全城一次生成一致。
CuratedTownPlan generateCuratedTownSector(int sx, int sz, bool shellOnly = true);

// 按所在街区返回手工片区中文名（HUD 位置行用）
const char* curatedDistrictName(float x, float z);

} // namespace city
