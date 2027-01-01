#pragma once

#include <cstddef>
#include <cstdint>

// 山河工程自己的地形、植被与预览参数；不再依赖 CityBlock 配置。
namespace rivercfg {
    inline constexpr float TERRAIN_WORLD_SIZE = 6144.0f;
    inline constexpr float TERRAIN_CELL_SIZE = 4.0f;
    inline constexpr float TERRAIN_WATER_LEVEL = 0.0f;
    inline constexpr float TERRAIN_MAIN_RIVER_HALF_WIDTH = 15.0f;
    inline constexpr float TERRAIN_MAIN_BANK_WIDTH = 18.0f;
    inline constexpr float TERRAIN_RIVER_BED_DEPTH = 3.2f;
    inline constexpr float TERRAIN_VALLEY_PLAIN_HALF_WIDTH = 310.0f;
    inline constexpr float TERRAIN_MOUNTAIN_BAND_WIDTH = 950.0f;
    inline constexpr float TERRAIN_MOUNTAIN_MAX_HEIGHT = 165.0f;

    inline constexpr float TERRAIN_MAIN_RIVER_POINTS[][2] = {
        {-520.0f, -3350.0f}, {-240.0f, -2700.0f}, {-440.0f, -2050.0f}, {-170.0f, -1450.0f},
        {150.0f, -920.0f}, {-70.0f, -360.0f}, {210.0f, 120.0f}, {80.0f, 720.0f},
        {-190.0f, 1280.0f}, {60.0f, 1850.0f}, {300.0f, 2450.0f}, {130.0f, 3350.0f},
    };
    inline constexpr float TERRAIN_TRIB_RIVER_POINTS[][2] = {
        {3450.0f, -1980.0f}, {2620.0f, -1480.0f}, {2120.0f, -1230.0f}, {1690.0f, -1040.0f},
        {1260.0f, -740.0f}, {900.0f, -340.0f}, {610.0f, -40.0f}, {350.0f, 70.0f}, {195.0f, 168.0f},
    };
    inline constexpr size_t TERRAIN_MAIN_RIVER_POINT_COUNT = sizeof(TERRAIN_MAIN_RIVER_POINTS) / sizeof(TERRAIN_MAIN_RIVER_POINTS[0]);
    inline constexpr size_t TERRAIN_TRIB_RIVER_POINT_COUNT = sizeof(TERRAIN_TRIB_RIVER_POINTS) / sizeof(TERRAIN_TRIB_RIVER_POINTS[0]);

    inline constexpr uint32_t TERRAIN_VIEW_SEED = 20261227u;
    inline constexpr float TERRAIN_VIEW_CELL_SIZE = 8.0f;
    inline constexpr float TERRAIN_VIEW_FOG_START = 2200.0f;
    inline constexpr float TERRAIN_VIEW_FOG_END = 7800.0f;
    inline constexpr float TERRAIN_VIEW_NEAR_Z = 1.2f;
    inline constexpr float TERRAIN_VIEW_FAR_Z = 9500.0f;
    inline constexpr float TERRAIN_VIEW_WATER_LIFT = 0.35f;
    inline constexpr float TERRAIN_VIEW_WATER_DEPTH_ENCODE_RANGE = 6.0f;
    inline constexpr float TERRAIN_VIEW_WATER_WAVE_STRENGTH = 1.0f;
    inline constexpr float TERRAIN_VIEW_WATER_FLOW_SPEED = 1.0f;
    inline constexpr float TERRAIN_VIEW_FLY_SPEED = 260.0f;
    inline constexpr float TERRAIN_VIEW_WALK_SPEED = 12.0f;
    inline constexpr float TERRAIN_VIEW_SPEED_MULT = 4.0f;

    inline constexpr float TERRAIN_VIEW_VEG_SPACING = 14.0f;
    inline constexpr float TERRAIN_VIEW_VEG_JITTER = 0.42f;
    inline constexpr float TERRAIN_VIEW_VEG_DENSITY = 1.0f;
    inline constexpr float TERRAIN_VIEW_TREE_LINE = 110.0f;
    inline constexpr float TERRAIN_VIEW_TREE_MAX_SLOPE = 24.0f;
} // namespace rivercfg
