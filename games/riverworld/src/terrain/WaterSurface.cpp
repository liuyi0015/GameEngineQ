#include "WaterSurface.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace riverworld::terrain {

    WaterDepthField buildWaterDepthField(const TerrainMap& map, float waterY, float encodeRange) {
        if (map.cols < 2 || map.rows < 2 ||
            map.heights.size() != static_cast<size_t>(map.cols) * static_cast<size_t>(map.rows)) {
            throw std::invalid_argument("WaterDepthField: 高度场尺寸非法或 heights 长度不匹配");
        }
        if (!std::isfinite(waterY) || !std::isfinite(encodeRange) || encodeRange <= 0.0f) {
            throw std::invalid_argument("WaterDepthField: waterY 必须有限且 encodeRange 必须为正有限值");
        }

        WaterDepthField out;
        out.width = map.cols;
        out.height = map.rows;
        out.waterY = waterY;
        out.encodeRange = encodeRange;
        out.rgba.resize(static_cast<size_t>(out.width) * static_cast<size_t>(out.height) * 4u, 0u);

        for (int iz = 0; iz < map.rows; ++iz) {
            for (int ix = 0; ix < map.cols; ++ix) {
                const size_t idx = static_cast<size_t>(iz * map.cols + ix);
                const float h = map.heights[idx];
                const float depth = std::max(0.0f, waterY - h);
                const float norm = std::clamp(depth / encodeRange, 0.0f, 1.0f);
                const auto encoded = static_cast<uint8_t>(std::lround(norm * 255.0f));
                const size_t o = idx * 4u;
                out.rgba[o + 0] = encoded;
                out.rgba[o + 1] = encoded; // G 同步存一份灰度，便于离屏调试查看水深灰度图
                out.rgba[o + 2] = encoded;
                out.rgba[o + 3] = 255u;
            }
        }
        return out;
    }

    Vec2f waterDepthUvAtGrid(const TerrainMap& map, int ix, int iz) {
        if (map.cols < 1 || map.rows < 1 || ix < 0 || ix >= map.cols || iz < 0 || iz >= map.rows) {
            throw std::out_of_range("waterDepthUvAtGrid: 网格索引越界");
        }
        return Vec2f{ (static_cast<float>(ix) + 0.5f) / static_cast<float>(map.cols),
                      (static_cast<float>(iz) + 0.5f) / static_cast<float>(map.rows) };
    }

} // namespace riverworld::terrain
