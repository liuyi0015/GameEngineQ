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

    // 资源与固定城市资产目录。城市/楼体/室内由离线导出器烘焙，游戏运行时不生成城市。
    inline constexpr uint32_t WORLD_SEED = 20261227u;
    inline constexpr const char* FONT_PATH = "assets/font/1.ttf";
    inline constexpr const char* CITY_ASSET_DIR = "assets/city";

    // 雾效与可见性裁剪（改了 FOG_END 注意远景：雾完全遮蔽前能看到远景细节）
    inline constexpr float FOG_COLOR_R = 0.93f, FOG_COLOR_G = 0.66f, FOG_COLOR_B = 0.50f;
    inline constexpr float FOG_START = 115.0f;
    inline constexpr float FOG_END = 380.0f;
    // 精品固定城：4×4 手工主题街区；scene.json 与 prefab JSON 是唯一城市数据来源。
    inline constexpr int TOWN_GRID_BLOCKS = 4;
    static_assert(TOWN_GRID_BLOCKS == 4, "静态资产城市固定为 4×4 街区");
    inline constexpr float TOWN_BOUND = static_cast<float>(TOWN_GRID_BLOCKS / 2) * 112.0f + 4.0f; // 驾驶边界（米）
    inline constexpr float INTERIOR_DRAW_DIST = 54.0f;   // 距楼外墙外沿小于该距离才开启室内网格实体
    // 外观与物理仍按距离流式建拆；楼栋完整室内数据始终来自已加载 prefab，不做运行时补全。
    // 远处始终使用真实低模 prefab；只有近处高清外观需要等待完整楼栋 JSON。
    inline constexpr float SECTOR_DETAIL_DIST = 160.0f;
    inline constexpr float SECTOR_COARSE_DIST = 430.0f;
    inline constexpr float SECTOR_UNLOAD_DIST = 500.0f;
    inline constexpr float SECTOR_ACTIVE_DIST = 150.0f;
    inline constexpr float SECTOR_DEACTIVE_DIST = 200.0f;
    inline constexpr int SECTOR_MESH_BUDGET = 1;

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

} // namespace citycfg
