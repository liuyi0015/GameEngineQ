#pragma once

#include <cstddef>
#include <cstdint>

// 城市工程自己的窗口、循环、渲染距离与玩法上限（引擎级上限见 engine/src/Config.h）。
namespace citycfg {
    // 窗口与主循环
    inline constexpr const char* WINDOW_TITLE = "无人街区 · CityBlock";
    inline constexpr int WINDOW_WIDTH = 1280;
    inline constexpr int WINDOW_HEIGHT = 720;
    inline constexpr int VSYNC = 0;
    inline constexpr double FIXED_DT = 1.0 / 60.0;
    inline constexpr double MAX_FRAME_DT = 0.1;      // 单帧最大 dt（秒），卡顿后防大步长穿模
    inline constexpr int MAX_FIXED_STEPS = 6;        // 单帧最多补跑固定步数（防螺旋死亡）

    // 资源与世界生成
    inline constexpr const char* FONT_PATH = "assets/font/1.ttf";
    inline constexpr uint32_t WORLD_SEED = 20261227u;

    // 雾效与可见性裁剪（改了 FOG_END 注意远景：雾完全遮蔽前能看到远景细节）
    inline constexpr float FOG_COLOR_R = 0.93f, FOG_COLOR_G = 0.66f, FOG_COLOR_B = 0.50f;
    inline constexpr float FOG_START = 115.0f;
    inline constexpr float FOG_END = 380.0f;
    // 手工固定城规模：每边街区数，可填 4（原版）、24（约 2.7km）、64（约 7.2km）或 256（约 28.7km 见方）。道路仍在 k*112 上，
    // 街区中心在 (k+0.5)*112；中心 4×4 街区永远保持原版手工布局（薄荷楼/出生点都在其中）。
    inline constexpr int TOWN_GRID_BLOCKS = 256;
    static_assert(TOWN_GRID_BLOCKS == 4 || TOWN_GRID_BLOCKS == 24 || TOWN_GRID_BLOCKS == 64 || TOWN_GRID_BLOCKS == 256,
                  "TOWN_GRID_BLOCKS 只支持 4、24、64 或 256");
    inline constexpr float TOWN_BOUND = static_cast<float>(TOWN_GRID_BLOCKS / 2) * 112.0f + 4.0f; // 驾驶边界（米）
    inline constexpr float INTERIOR_DRAW_DIST = 54.0f;   // 距楼外墙外沿小于该距离才开启室内网格实体
    // 生成 LOD / 街区流式：启动只建空分桶；按距离生成外壳与道路、建拆外观网格与物理体、补全/回收室内数据
    inline constexpr float SECTOR_DETAIL_DIST = 260.0f;   // 小于此距离分桶外观用精细网格
    inline constexpr float SECTOR_COARSE_DIST = 430.0f;   // 大于此距离不建外观网格（雾尽 380m 外不可见）
    inline constexpr float SECTOR_UNLOAD_DIST = 500.0f;   // 外观网格销毁距离（滞回）
    inline constexpr float SECTOR_ACTIVE_DIST = 150.0f;   // 分桶物理体/道具激活距离
    inline constexpr float SECTOR_DEACTIVE_DIST = 200.0f; // 物理体/道具回收距离（滞回）
    inline constexpr float BUILDING_FULL_DIST = 90.0f;    // 楼内完整数据补全距离（覆盖室内网格 54m 与步行碰撞 30m）
    inline constexpr float BUILDING_SHELL_DIST = 140.0f;  // 完整数据回收为外壳的距离（滞回）
    inline constexpr int SECTOR_MESH_BUDGET = 3;          // 每帧最多建/换的分桶外观网格数
    inline constexpr int BUILDING_HYDRATE_BUDGET = 8;     // 每帧最多补全/回收的楼栋数

    // 对象池与小地图视野上限（池子预创建固定数量实体复用，调大记得看 HUD 性能）
    inline constexpr int LIGHT_POOL_COUNT = 10;          // 室内局部点光池数量
    inline constexpr int MINIMAP_POOL_SIZE = 104;        // 小地图图元池大小
    inline constexpr float MINIMAP_VIEW_HALF_SPAN = 190.0f; // 小地图半视野覆盖的世界距离（米）
    inline constexpr int ROAD_GRID_MIN = -TOWN_GRID_BLOCKS / 2;  // 固定城道路网格 k 范围（k*CHUNK_PITCH）
    inline constexpr int ROAD_GRID_MAX = TOWN_GRID_BLOCKS / 2;

    // 车辆手感
    inline constexpr float CAR_MAX_FORWARD_SPEED = 34.0f; // m/s（约 122 km/h）
    inline constexpr float CAR_MAX_REVERSE_SPEED = 11.0f; // m/s

    // F5/F8 调试插件（DevToolPlugin）本游戏侧参数
    inline constexpr const char* DEVTOOL_OUTPUT_DIR = "feedback";
    inline constexpr float DEVTOOL_NEARBY_RADIUS = 8.0f;
    inline constexpr int DEVTOOL_NEARBY_MAX_COUNT = 8;

    // 自然底图（程序化地形/河流/用地分级）默认参数：先山河后城市，种子固定可复现。
    // 详见 src/terrain/TerrainMap.h 的 TerrainParams（也可在代码里单参覆盖）。
    inline constexpr float TERRAIN_WORLD_SIZE = 6144.0f;       // 6.144km 见方画布
    inline constexpr float TERRAIN_CELL_SIZE = 4.0f;           // 高度场采样格距（米）
    inline constexpr float TERRAIN_WATER_LEVEL = 0.0f;         // 统一水面高程
    inline constexpr float TERRAIN_MAIN_RIVER_HALF_WIDTH = 15.0f; // 干流半宽 15m（全宽 30m）
    inline constexpr float TERRAIN_MAIN_BANK_WIDTH = 18.0f;
    inline constexpr float TERRAIN_RIVER_BED_DEPTH = 3.2f;
    inline constexpr float TERRAIN_VALLEY_PLAIN_HALF_WIDTH = 310.0f; // 河谷平原单侧半宽
    inline constexpr float TERRAIN_MOUNTAIN_BAND_WIDTH = 950.0f;     // 平原到高山过渡带宽
    inline constexpr float TERRAIN_MOUNTAIN_MAX_HEIGHT = 165.0f;
    // 主干流样条控制点（x, z，单位米；北负 z -> 南正 z，蜿蜒穿过中部盆地）
    inline constexpr float TERRAIN_MAIN_RIVER_POINTS[][2] = {
        {-520.0f, -3350.0f}, {-240.0f, -2700.0f}, {-440.0f, -2050.0f}, {-170.0f, -1450.0f},
        {150.0f, -920.0f}, {-70.0f, -360.0f}, {210.0f, 120.0f}, {80.0f, 720.0f},
        {-190.0f, 1280.0f}, {60.0f, 1850.0f}, {300.0f, 2450.0f}, {130.0f, 3350.0f},
    };
    // 支流控制点（东侧画布外山林发源，蜿蜒向西南斜汇入干流，形成自然河口）
    inline constexpr float TERRAIN_TRIB_RIVER_POINTS[][2] = {
        {3450.0f, -1980.0f}, {2620.0f, -1480.0f}, {2120.0f, -1230.0f}, {1690.0f, -1040.0f},
        {1260.0f, -740.0f}, {900.0f, -340.0f}, {610.0f, -40.0f}, {350.0f, 70.0f}, {195.0f, 168.0f},
    };
    inline constexpr size_t TERRAIN_MAIN_RIVER_POINT_COUNT = sizeof(TERRAIN_MAIN_RIVER_POINTS) / sizeof(TERRAIN_MAIN_RIVER_POINTS[0]);
    inline constexpr size_t TERRAIN_TRIB_RIVER_POINT_COUNT = sizeof(TERRAIN_TRIB_RIVER_POINTS) / sizeof(TERRAIN_TRIB_RIVER_POINTS[0]);

    // 3D 山河预览器（独立目标 CityTerrain3D）参数
    inline constexpr uint32_t TERRAIN_VIEW_SEED = 20261227u;   // 主人选定的种子
    inline constexpr float TERRAIN_VIEW_CELL_SIZE = 8.0f;      // 3D 地形网格采样格距（米），769x769 顶点
    inline constexpr float TERRAIN_VIEW_FOG_START = 2200.0f;   // 大气雾起止（保留高空鸟瞰的远山层次）
    inline constexpr float TERRAIN_VIEW_FOG_END = 7800.0f;
    inline constexpr float TERRAIN_VIEW_NEAR_Z = 1.2f;         // 拉开近远裁剪比，减轻远距离深度抖动
    inline constexpr float TERRAIN_VIEW_FAR_Z = 9500.0f;
    inline constexpr float TERRAIN_VIEW_WATER_LIFT = 0.35f;    // 水面略高于基准，覆盖 8m 网格浅滩锯齿
    inline constexpr float TERRAIN_VIEW_FLY_SPEED = 260.0f;    // 飞行速度 m/s（Shift x4 加速）
    inline constexpr float TERRAIN_VIEW_WALK_SPEED = 12.0f;    // 贴地漫游速度 m/s（Shift x4 奔跑）
    inline constexpr float TERRAIN_VIEW_SPEED_MULT = 4.0f;
    // 自然植被散布：规则格点带确定性抖动，按海拔/坡度/距河距离决定群落与密度
    inline constexpr float TERRAIN_VIEW_VEG_SPACING = 14.0f;
    inline constexpr float TERRAIN_VIEW_VEG_JITTER = 0.42f;    // 单格归一化抖动幅度，避免行列感
    inline constexpr float TERRAIN_VIEW_VEG_DENSITY = 1.0f;    // 全局密度倍率，0 可关闭植被
    inline constexpr float TERRAIN_VIEW_TREE_LINE = 110.0f;    // 乔木林线（相对水面海拔，米）
    inline constexpr float TERRAIN_VIEW_TREE_MAX_SLOPE = 24.0f;

} // namespace citycfg
