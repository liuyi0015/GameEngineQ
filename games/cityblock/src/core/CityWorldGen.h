#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "CityRules.h"
#include "WalkPhysics.h"

namespace city {

enum class BuildingKind {
    Shop = 0,       // 便利店/零售铺
    Cafe,           // 咖啡馆/餐厅
    Apartment,      // 公寓住宅
    Office,         // 写字楼/工作室
    Warehouse       // 仓储库房
};

// 手工立面/屋顶风格：Standard 为旧程序化方窗盒（默认兼容旧测试）；其余由 TownExterior 生成专属外观网格
enum class FacadeStyle : int {
    Standard = 0,
    TownhouseGable = 1,   // 坡屋顶洋房/住宅
    BalconyApartment = 2, // 退台阳台花园公寓
    RibbonOffice = 3,     // 横向幕墙灯带写字楼
    ShopArcade = 4,       // 一层骑楼柱廊与条纹雨棚商店街
    CornerChamfer = 5,    // 转角八角凸窗塔楼+尖顶
    CourtyardLoft = 6,    // 红砖工业大格窗工坊
    Pavilion = 7          // 庭院木柱大挑檐茶室
};

const char* buildingKindName(BuildingKind kind); // 中文名（UTF-8）

// 室内局部平面模数（单位：米；局部坐标 x ∈ [0, iw], z ∈ [0, id]，所有旋转前的户型推导都在这个坐标系）：
// - 走廊：x ∈ [0, CORR_W]，z ∈ [0, id]（南、北、西三向均有真实外门直通走廊）。
// - 楼梯间：x ∈ [CORR_W, lw]，z ∈ [0, STAIR_SD]，紧挨走廊东侧；楼梯门开在 x=CORR_W 墙上、南侧楼层平台范围内。
// - 左列房间：x ∈ [CORR_W, lw]，z ∈ [STAIR_SD, id] 按 k 行切分（每间西墙开走廊门、东墙开右列连通门）。
// - 右列房间：x ∈ [lw, iw]，z ∈ [0, id] 用同一组 z 行界切分（首间在楼梯间东侧，经 z=STAIR_SD 门与下一间连通）。
inline constexpr float CORR_W = 2.8f;
inline constexpr float STAIR_SD = 8.8f;
inline constexpr float STAIR_LAND_N = 1.8f;  // 北侧中间平台深
inline constexpr float STAIR_LAND_S = 2.2f;  // 南侧楼层平台深（楼梯门落在这段实心平台上）
inline constexpr float WALL_T = 0.32f;       // 外墙厚度（中心线压在外边界线上）
inline constexpr float PART_T = 0.20f;       // 内隔墙厚度（中心线压在分隔线上）
inline constexpr float EXT_DOOR_H = 2.6f;
inline constexpr float INT_DOOR_H = 2.3f;
inline constexpr float INT_DOOR_W = 1.25f;

struct BuildingSpec {
    uint64_t uid = 0;
    uint32_t seed = 1;
    float cx = 0.0f, cz = 0.0f;     // 室内净矩形中心世界坐标
    float iw = 20.0f, id = 22.0f;   // 室内净宽（局部 x）与净深（局部 z），旋转前尺寸
    int rot = 0;                    // 0..3：局部偏移绕中心旋转 90°*rot（旋转矩阵行列式 +1，不翻转绕序）
    int floors = 3;                 // 层数（2~5）
    BuildingKind groundKind = BuildingKind::Shop;
    BuildingKind upperKind = BuildingKind::Apartment;
    float wallR = 0.8f, wallG = 0.76f, wallB = 0.68f;
    float accentR = 0.8f, accentG = 0.3f, accentB = 0.2f;
    FacadeStyle facadeStyle = FacadeStyle::Standard;
    bool prefabInterior = false;    // true：关闭程序化随机家具与随机环门、房间顶灯不挂公共点光池（改由 JSON 预制体场景精细搭建）
    bool shellOnly = false;         // true：只生成外壳数据（外墙/外轮廓/外门点），跳过室内房间/楼梯/家具/灯具（远距楼省内存，走近后用同参数重新生成完整版）
};

struct DoorLocal {
    float x = 0.0f, z = 0.0f;       // 门洞中心（规范局部 x,z）
    bool alongX = false;            // true：墙沿局部 X 延伸（门洞开在水平墙上）；false：墙沿局部 Z 延伸
};

struct FloorRoomLocal {
    float x0 = 0.0f, z0 = 0.0f, x1 = 0.0f, z1 = 0.0f;
};

// 一栋楼烘焙后的纯数据（所有几何盒与斜坡均转为轴对齐世界坐标，渲染与碰撞共用同一份数据）：
struct BuildingInstance {
    uint64_t uid = 0;
    uint32_t seed = 1;                    // 生成种子（外壳楼补全时用同参数重建完整楼）
    float cx = 0.0f, cz = 0.0f;
    float iw = 0.0f, id = 0.0f;
    int rot = 0;
    int floors = 0;
    float lw = 0.0f; // 左块（含走廊与左列房间）局部总宽 splitX
    BuildingKind groundKind = BuildingKind::Shop, upperKind = BuildingKind::Apartment;
    float wallR = 1, wallG = 1, wallB = 1, accentR = 1, accentG = 1, accentB = 1;
    FacadeStyle facadeStyle = FacadeStyle::Standard;
    std::vector<ColoredBox> wallBoxes;      // 结构外墙墙段（含真实门洞），自定义立面外观直接画这组墙盒
    AABB footprint{};                       // 外墙外沿 AABB（车辆碰撞、小地图、室内激活距离用）
    std::vector<ColoredBox> exteriorBoxes;  // 外墙/窗玻璃/窗台/雨棚/招牌/屋顶女儿墙（并入区块静态外观网格）
    std::vector<ColoredBox> interiorBoxes;  // 室内楼板/台阶/隔墙/家具/灯具盒（独立室内网格实体，近距 Enabled）
    std::vector<Box3> blockers;             // 墙（含门楣）、家具、台阶、楼梯平台的水平碰撞盒（与 interiorBoxes 同源）
    std::vector<Box3> supportBoxes;         // 楼板/平台/台阶/家具盒（行走支撑高度取 maxY）
    std::vector<RampSurface> ramps;         // 可选斜坡面（新楼梯直接用真实台阶盒，不再依赖额外斜坡近似，通常为空）
    std::vector<Box3> nonSolidDecorBoxes;   // 显式声明不参与碰撞的装饰盒（如天花吸顶灯盘），供搭建校验器豁免
    std::vector<Vec3f> lampPoints;          // 走廊（及非预制体楼房间）天花灯位置（供动态点光源池分配）
    std::vector<Vec3f> exteriorDoorPoints;  // 各室外门洞中心落点（供测试/下车点参考）
    std::vector<FloorRoomLocal> roomsLocal; // 规范局部房间列表（不含走廊与楼梯间）
    bool prefabInterior = false;            // 是否使用 JSON 预制体室内场景
    std::vector<DoorLocal> interiorDoorsLocal;          // 全部内门门洞中心与朝向（各层共用），供门洞净空校验
    std::vector<std::vector<Vec2>> roomDoorPtsLocal;     // 各房间门口内侧落点（规范局部，各层共用），供通道校验
    std::vector<ColoredBox> furnitureBoxes; // 预制体家具实心盒（由 ECS 预制体实体渲染，不并入 interiorBoxes；供测试与校验用）

    void localToWorld(float lx, float lz, float& wx, float& wz) const;
    void worldToLocal(float wx, float wz, float& lx, float& lz) const;
    Box3 localBoxToWorld(float lx0, float lz0, float lx1, float lz1, float wy0, float wy1) const;
};

BuildingInstance generateBuilding(const BuildingSpec& spec);

// 从 BuildingInstance 反推 BuildingSpec（含 seed，外壳楼按此重新生成完整数据，确定性一致）
BuildingSpec buildingSpecFromInstance(const BuildingInstance& b);

struct PropSpawn {
    float x = 0.0f, z = 0.0f;
    float sx = 0.85f, sy = 0.85f, sz = 0.85f;
    float r = 0.74f, g = 0.55f, b = 0.32f;
    std::string prefabId; // 静态城市资产中的外观 prefab；物理尺寸仍由上方字段记录
};

struct ChunkData {
    int cx = 0, cz = 0;
    float minX = 0.0f, maxX = 0.0f, minZ = 0.0f, maxZ = 0.0f; // 区块地面覆盖域（互相无缝拼接、无重叠）
    std::vector<BuildingInstance> buildings;
    std::vector<PropSpawn> props;
};

// 区块 (cx,cz) 覆盖域为 [cx*PITCH - 9, (cx+1)*PITCH - 9]：内含中心位于 cx*PITCH 的完整 18m 宽马路 + 94m 街区内院。
ChunkData generateChunkData(int cx, int cz, uint32_t worldSeed);
bool computeChunkCoord(float wx, float wz, int& cx, int& cz); // 按区块覆盖域归属计算所在区块索引

// 为开放世界快递任务在 (wx,wz) 周围生成落在沥青车道上的候选取送点（不落在斑马线/路口中央）。
std::vector<Vec2> generateRoadWaypointsNear(float wx, float wz, int ringRadius = 2);

} // namespace city
