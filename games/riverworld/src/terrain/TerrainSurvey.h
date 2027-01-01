#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace riverworld::terrain {

    struct TerrainMap;

    enum class SurveyMode {
        Composite, // 规划适宜性色带 + 地形山体光影 + 等高线（挑城市选址用）
        Relief     // 纯地形分层设色 + 强山体晕渲 + 水系（看山河形态用）
    };

    // RGB 字节缓冲（3 字节/像素，行优先），纯内存生成不依赖 SDL/OpenGL。
    struct SurveyImage {
        int width = 0;
        int height = 0;
        std::vector<uint8_t> rgb;
    };

    SurveyImage renderTerrainSurvey(const TerrainMap& map, int imageSize = 1536, SurveyMode mode = SurveyMode::Composite);

    // 自带标准 PNG 编码（zlib stored 块 + Adler32/CRC32），零第三方依赖，失败抛 std::runtime_error。
    void saveSurveyPng(const std::string& path, const SurveyImage& img);

} // namespace riverworld::terrain
