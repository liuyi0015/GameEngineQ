#include "Vegetation.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "../Config.h"

namespace riverworld::terrain {
namespace {

    uint32_t mix32(uint32_t v) {
        v ^= v >> 16;
        v *= 0x7FEB352Du;
        v ^= v >> 15;
        v *= 0x846CA68Bu;
        return v ^ (v >> 16);
    }

    uint32_t pointHash(uint32_t seed, int ix, int iz, uint32_t salt) {
        return mix32(seed ^ static_cast<uint32_t>(ix) * 0x9E3779B9u ^
                     static_cast<uint32_t>(iz) * 0x85EBCA77u ^ salt);
    }

    float unit01(uint32_t h) {
        return static_cast<float>(h >> 8) * (1.0f / 16777216.0f);
    }

    float treeProbability(LandClass cls) {
        switch (cls) {
            case LandClass::Riparian: return 0.42f;       // 大河岸带是连续的高大乔木林，不提前为城市砍稀
            case LandClass::FlatBuildable: return 0.24f;
            case LandClass::GentleSlope: return 0.52f;
            case LandClass::ModerateSlope: return 0.36f;
            case LandClass::SteepRock: return 0.045f;
            default: return 0.0f;
        }
    }

} // namespace

VegetationParams VegetationParams::makeDefault() {
    VegetationParams p;
    p.spacing = rivercfg::TERRAIN_VIEW_VEG_SPACING;
    p.jitter = rivercfg::TERRAIN_VIEW_VEG_JITTER;
    p.density = rivercfg::TERRAIN_VIEW_VEG_DENSITY;
    p.treeLine = rivercfg::TERRAIN_VIEW_TREE_LINE;
    p.treeMaxSlope = rivercfg::TERRAIN_VIEW_TREE_MAX_SLOPE;
    return p;
}

VegetationField generateVegetation(const TerrainMap& map, const VegetationParams& params) {
    if (map.cols <= 0 || map.rows <= 0) throw std::runtime_error("植被生成需要有效地形");
    if (params.spacing <= 0.0f || params.jitter < 0.0f || params.jitter > 0.5f || params.density < 0.0f) {
        throw std::runtime_error("植被散布参数非法");
    }

    VegetationField field;
    if (params.density == 0.0f) return field;
    const int nx = std::max(1, static_cast<int>(map.params.worldSize / params.spacing));
    const int nz = nx;
    const float step = map.params.worldSize / static_cast<float>(nx);
    const float seedPhase = static_cast<float>(map.params.seed & 1023u) * 0.0017f;
    field.points.reserve(static_cast<size_t>(nx) * static_cast<size_t>(nz) / 5);

    auto append = [&](VegetationKind kind, float x, float y, float z, float scale, uint32_t variation) {
        field.points.push_back({x, y, z, scale, variation, kind});
        ++field.counts[static_cast<size_t>(kind)];
    };

    for (int iz = 0; iz < nz; ++iz) {
        for (int ix = 0; ix < nx; ++ix) {
            const uint32_t h0 = pointHash(map.params.seed, ix, iz, 0xA511E9B3u);
            const float jx = (unit01(h0) - 0.5f) * 2.0f * params.jitter;
            const float jz = (unit01(pointHash(map.params.seed, ix, iz, 0x63D83595u)) - 0.5f) * 2.0f * params.jitter;
            const float x = map.originX + (static_cast<float>(ix) + 0.5f + jx) * step;
            const float z = map.originZ + (static_cast<float>(iz) + 0.5f + jz) * step;
            const float y = map.heightAt(x, z);
            const float above = y - map.params.waterLevel;
            if (above < 0.42f) continue; // 不长在河床或新抬水面的水下

            const float slope = map.slopeDegAt(x, z);
            const float riverDist = map.riverDistanceFastAt(x, z);
            const uint32_t h1 = pointHash(map.params.seed, ix, iz, 0xC2B2AE3Du);
            const float r1 = unit01(h1);

            // 滨水芦苇丛：只在浅水岸带，单片网格由多片几何苇叶组成。
            if (above < 1.85f && slope < 11.0f && riverDist < 72.0f) {
                if (r1 < 0.46f * params.density) {
                    append(VegetationKind::Reed, x, y, z, 0.70f + 0.80f * unit01(h1 ^ 0x9E3779B9u), h0);
                }
                continue;
            }
            if (above < 1.35f) continue;

            const LandClass cls = map.classAt(x, z);
            const float cluster = 0.5f + 0.5f * std::sin(x * 0.0027f + seedPhase) *
                                                   std::cos(z * 0.0031f - seedPhase * 0.7f);
            const float altitudeFade = std::clamp((params.treeLine - above) / 24.0f, 0.0f, 1.0f);
            const float riverInfluence = std::clamp((150.0f - riverDist) / 150.0f, 0.0f, 1.0f);
            const float pTree = treeProbability(cls) * (0.55f + 0.90f * cluster) *
                                (1.0f + 0.55f * riverInfluence) * altitudeFade * params.density;
            if (slope <= params.treeMaxSlope && above < params.treeLine && r1 < pTree) {
                const float r2 = unit01(pointHash(map.params.seed, ix, iz, 0x27D4EB2Fu));
                const bool pine = above > 42.0f || (above > 22.0f && r2 < 0.48f) || r2 < 0.12f;
                // 自然乔木约 12~22m；大河附近的杨树/阔叶林更高，河岸不提前为城市留稀疏空地。
                const float treeScale = (1.55f + 0.65f * r2) * (1.0f + 0.25f * riverInfluence);
                append(pine ? VegetationKind::Pine : VegetationKind::Broadleaf,
                       x, y, z, treeScale, h0);
                continue;
            }

            // 乔木未占据的位置少量补灌木；高寒/陡坡只留低矮植被，避免岩石上长满大树。
            const float shrubBase = (cls == LandClass::ModerateSlope || cls == LandClass::SteepRock) ? 0.065f : 0.032f;
            if (above < params.treeLine + 22.0f && slope < 27.0f &&
                unit01(pointHash(map.params.seed, ix, iz, 0x165667B1u)) < shrubBase * params.density) {
                const float r3 = unit01(pointHash(map.params.seed, ix, iz, 0xD3A2646Cu));
                append(VegetationKind::Shrub, x, y, z, 0.65f + 0.75f * r3, h0);
            }
        }
    }
    field.points.shrink_to_fit();
    return field;
}

} // namespace riverworld::terrain
