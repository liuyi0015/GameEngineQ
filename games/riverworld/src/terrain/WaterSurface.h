#pragma once

#include <cstdint>
#include <vector>

#include "TerrainMap.h"

namespace riverworld::terrain {

    // 与高度场网格逐点对齐的水深图（RGBA8 行优先，R = clamp(水深 / encodeRange, 0, 1) * 255）。
    // 纯 CPU 数据，不依赖 SDL/GPU；由调用方包装成贴图交给 3d_water 管线，用 LINEAR 过滤还原连续水深。
    struct WaterDepthField {
        int width = 0;
        int height = 0;
        float waterY = 0.0f;
        float encodeRange = 6.0f;
        std::vector<uint8_t> rgba;
    };

    // 按水深编码（水深 = max(0, waterY - 地面高程)）；encodeRange 必须为正有限值。
    WaterDepthField buildWaterDepthField(const TerrainMap& map, float waterY, float encodeRange);

    // 网格点 (ix, iz) 对应的贴图 UV：对准 texel 中心 (ix+0.5)/width，避免半像素偏移与边界 REPEAT 串边。
    Vec2f waterDepthUvAtGrid(const TerrainMap& map, int ix, int iz);

} // namespace riverworld::terrain
