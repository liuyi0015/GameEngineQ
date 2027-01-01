#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "TerrainMap.h"

namespace riverworld::terrain {

    enum class VegetationKind : uint8_t {
        Broadleaf = 0,
        Pine = 1,
        Shrub = 2,
        Reed = 3,
    };

    struct VegetationParams {
        float spacing = 14.0f;
        float jitter = 0.42f;
        float density = 1.0f;
        float treeLine = 110.0f;
        float treeMaxSlope = 24.0f;

        static VegetationParams makeDefault();
    };

    // 纯数据植被点位。y 已贴合地形，scale 与 variation 供不同渲染器生成自己的植被网格。
    struct VegetationPoint {
        float x = 0.0f, y = 0.0f, z = 0.0f;
        float scale = 1.0f;
        uint32_t variation = 0;
        VegetationKind kind = VegetationKind::Broadleaf;
    };

    struct VegetationField {
        std::vector<VegetationPoint> points;
        std::array<size_t, 4> counts{};
    };

    // 同一张 TerrainMap 必定得到同一组点位；不创建 ECS 实体，不依赖 SDL/GPU。
    VegetationField generateVegetation(const TerrainMap& map, const VegetationParams& params);

} // namespace riverworld::terrain
