#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <string>

#include "../src/terrain/TerrainMap.h"
#include "../src/terrain/TerrainSurvey.h"

using namespace riverworld::terrain;

int main(int argc, char* argv[]) {
    std::string outDir = "terrain_preview";
    if (argc >= 2) outDir = argv[1];

    std::vector<uint32_t> seeds = {20261227u, 20261228u, 20261229u};
    if (argc >= 4) {
        seeds.clear();
        for (int i = 2; i < argc; ++i) {
            seeds.push_back(static_cast<uint32_t>(std::stoul(argv[i])));
        }
    }

    std::error_code ec;
    std::filesystem::create_directories(outDir, ec);
    if (ec) {
        std::cerr << "创建输出目录失败: " << outDir << std::endl;
        return 2;
    }

    for (uint32_t seed : seeds) {
        TerrainParams params = TerrainParams::makeDefault();
        params.seed = seed;

        const auto t0 = std::chrono::steady_clock::now();
        TerrainMap map = generateTerrain(params);
        const auto t1 = std::chrono::steady_clock::now();

        size_t nWater = 0, nRip = 0, nFlat = 0, nGentle = 0, nMod = 0, nSteep = 0;
        float hMin = 1e9f, hMax = -1e9f;
        for (size_t i = 0; i < map.heights.size(); ++i) {
            hMin = std::min(hMin, map.heights[i]);
            hMax = std::max(hMax, map.heights[i]);
            switch (map.classes[i]) {
                case LandClass::Water: ++nWater; break;
                case LandClass::Riparian: ++nRip; break;
                case LandClass::FlatBuildable: ++nFlat; break;
                case LandClass::GentleSlope: ++nGentle; break;
                case LandClass::ModerateSlope: ++nMod; break;
                case LandClass::SteepRock: ++nSteep; break;
            }
        }
        const double total = static_cast<double>(map.heights.size());
        const double genMs = std::chrono::duration<double, std::milli>(t1 - t0).count();

        std::printf("[seed=%u] 生成耗时=%.0f ms | 高程范围 %.1f~%.1f m\n", seed, genMs, hMin, hMax);
        std::printf("  用地占比: 宜建平地=%.1f%% 缓坡=%.1f%% 中坡=%.1f%% 滨水=%.1f%% 水面=%.1f%% 陡坡裸岩=%.1f%%\n",
                    nFlat * 100.0 / total, nGentle * 100.0 / total, nMod * 100.0 / total,
                    nRip * 100.0 / total, nWater * 100.0 / total, nSteep * 100.0 / total);
        std::printf("  推荐主城选址(1.2km见方): 中心=(%.0f, %.0f), 平均宜建分=%.3f\n",
                    map.recommendedSite.centerX, map.recommendedSite.centerZ, map.recommendedSite.meanBuildability);

        const std::string base = outDir + "/terrain_" + std::to_string(seed);
        saveSurveyPng(base + "_landuse.png", renderTerrainSurvey(map, 1536, SurveyMode::Composite));
        saveSurveyPng(base + "_relief.png", renderTerrainSurvey(map, 1536, SurveyMode::Relief));
        std::printf("  已写出: %s_landuse.png / _relief.png\n", base.c_str());
    }
    return 0;
}
