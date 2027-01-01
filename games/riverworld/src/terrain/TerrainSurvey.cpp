#include "TerrainSurvey.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>

#include "TerrainMap.h"

namespace riverworld::terrain {
namespace {

    struct Color { uint8_t r, g, b; };
    Color mixc(Color a, Color b, float t) {
        t = std::clamp(t, 0.0f, 1.0f);
        return Color{static_cast<uint8_t>(a.r + (b.r - a.r) * t + 0.5f),
                     static_cast<uint8_t>(a.g + (b.g - a.g) * t + 0.5f),
                     static_cast<uint8_t>(a.b + (b.b - a.b) * t + 0.5f)};
    }
    Color scalec(Color c, float k) {
        return Color{static_cast<uint8_t>(std::clamp(c.r * k, 0.0f, 255.0f)),
                     static_cast<uint8_t>(std::clamp(c.g * k, 0.0f, 255.0f)),
                     static_cast<uint8_t>(std::clamp(c.b * k, 0.0f, 255.0f))};
    }

    class Canvas {
    public:
        SurveyImage img;
        explicit Canvas(int size) {
            img.width = size; img.height = size;
            img.rgb.assign(static_cast<size_t>(size) * size * 3, 0);
        }
        void put(int x, int y, Color c) {
            if (x < 0 || y < 0 || x >= img.width || y >= img.height) return;
            uint8_t* p = &img.rgb[(static_cast<size_t>(y) * img.width + x) * 3];
            p[0] = c.r; p[1] = c.g; p[2] = c.b;
        }
        void rectFill(int x, int y, int w, int h, Color c) {
            for (int yy = y; yy < y + h; ++yy) for (int xx = x; xx < x + w; ++xx) put(xx, yy, c);
        }
        void rectBorder(int x, int y, int w, int h, int thick, Color c, bool dashed = false) {
            for (int t = 0; t < thick; ++t) {
                for (int xx = x; xx < x + w; ++xx) {
                    if (dashed && ((xx - x) % 22 >= 14)) continue;
                    put(xx, y + t, c); put(xx, y + h - 1 - t, c);
                }
                for (int yy = y; yy < y + h; ++yy) {
                    if (dashed && ((yy - y) % 22 >= 14)) continue;
                    put(x + t, yy, c); put(x + w - 1 - t, yy, c);
                }
            }
        }

        // 5x7 点阵 ASCII 字体（大写字母与数字，足够测绘图标注使用）
        static const char** glyph(char ch) {
            struct G { char c; const char* r[7]; };
            static const G table[] = {
                {'0', {"01110","10001","10011","10101","11001","10001","01110"}},
                {'1', {"00100","01100","00100","00100","00100","00100","01110"}},
                {'2', {"01110","10001","00001","00110","01000","10000","11111"}},
                {'3', {"11110","00001","00001","01110","00001","00001","11110"}},
                {'4', {"00010","00110","01010","10010","11111","00010","00010"}},
                {'5', {"11111","10000","11110","00001","00001","10001","01110"}},
                {'6', {"00110","01000","10000","11110","10001","10001","01110"}},
                {'7', {"11111","00001","00010","00100","01000","01000","01000"}},
                {'8', {"01110","10001","10001","01110","10001","10001","01110"}},
                {'9', {"01110","10001","10001","01111","00001","00010","01100"}},
                {'A', {"01110","10001","10001","11111","10001","10001","10001"}},
                {'B', {"11110","10001","10001","11110","10001","10001","11110"}},
                {'C', {"01110","10001","10000","10000","10000","10001","01110"}},
                {'D', {"11110","10001","10001","10001","10001","10001","11110"}},
                {'E', {"11111","10000","10000","11110","10000","10000","11111"}},
                {'F', {"11111","10000","10000","11110","10000","10000","10000"}},
                {'G', {"01110","10001","10000","10111","10001","10001","01111"}},
                {'H', {"10001","10001","10001","11111","10001","10001","10001"}},
                {'I', {"01110","00100","00100","00100","00100","00100","01110"}},
                {'J', {"00111","00010","00010","00010","10010","10010","01100"}},
                {'K', {"10001","10010","10100","11000","10100","10010","10001"}},
                {'L', {"10000","10000","10000","10000","10000","10000","11111"}},
                {'M', {"10001","11011","10101","10101","10001","10001","10001"}},
                {'N', {"10001","11001","10101","10011","10001","10001","10001"}},
                {'O', {"01110","10001","10001","10001","10001","10001","01110"}},
                {'P', {"11110","10001","10001","11110","10000","10000","10000"}},
                {'Q', {"01110","10001","10001","10001","10101","10010","01101"}},
                {'R', {"11110","10001","10001","11110","10100","10010","10001"}},
                {'S', {"01111","10000","10000","01110","00001","00001","11110"}},
                {'T', {"11111","00100","00100","00100","00100","00100","00100"}},
                {'U', {"10001","10001","10001","10001","10001","10001","01110"}},
                {'V', {"10001","10001","10001","10001","10001","01010","00100"}},
                {'W', {"10001","10001","10001","10101","10101","10101","01010"}},
                {'X', {"10001","10001","01010","00100","01010","10001","10001"}},
                {'Y', {"10001","10001","01010","00100","00100","00100","00100"}},
                {'Z', {"11111","00001","00010","00100","01000","10000","11111"}},
                {'-', {"00000","00000","00000","11111","00000","00000","00000"}},
                {'.', {"00000","00000","00000","00000","00000","01100","01100"}},
            };
            for (const auto& g : table) if (g.c == ch) {
                // 借用静态存储避免每次分配
                static const char* rows[7];
                for (int i = 0; i < 7; ++i) rows[i] = g.r[i];
                return rows;
            }
            static const char* emptyRows[7] = {"00000","00000","00000","00000","00000","00000","00000"};
            return emptyRows;
        }

        void text(int x, int y, const std::string& s, int scale, Color c) {
            int cx = x;
            for (char ch : s) {
                if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
                const char** rows = glyph(ch);
                for (int ry = 0; ry < 7; ++ry)
                    for (int rx = 0; rx < 5; ++rx)
                        if (rows[ry][rx] == '1')
                            rectFill(cx + rx * scale, y + ry * scale, scale, scale, c);
                cx += 6 * scale;
            }
        }
        void textBadge(int x, int y, const std::string& s, int scale, Color fg = {245, 245, 240}, Color bg = {30, 34, 40}) {
            const int w = static_cast<int>(s.size()) * 6 * scale;
            rectFill(x - 6, y - 6, w + 12, 7 * scale + 12, bg);
            text(x, y, s, scale, fg);
        }
    };

    uint32_t crc32Bytes(const uint8_t* data, size_t n) {
        static uint32_t table[256];
        static bool init = false;
        if (!init) {
            for (uint32_t i = 0; i < 256; ++i) {
                uint32_t c = i;
                for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
                table[i] = c;
            }
            init = true;
        }
        uint32_t c = 0xFFFFFFFFu;
        for (size_t i = 0; i < n; ++i) c = table[(c ^ data[i]) & 0xFFu] ^ (c >> 8);
        return c ^ 0xFFFFFFFFu;
    }

    void writeBE32(std::vector<uint8_t>& out, uint32_t v) {
        out.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
        out.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
        out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
        out.push_back(static_cast<uint8_t>(v & 0xFF));
    }

    void appendChunk(std::vector<uint8_t>& png, const char type[4], const std::vector<uint8_t>& data) {
        writeBE32(png, static_cast<uint32_t>(data.size()));
        const size_t typePos = png.size();
        for (int i = 0; i < 4; ++i) png.push_back(static_cast<uint8_t>(type[i]));
        png.insert(png.end(), data.begin(), data.end());
        const uint32_t crc = crc32Bytes(png.data() + typePos, 4 + data.size());
        writeBE32(png, crc);
    }

} // namespace

SurveyImage renderTerrainSurvey(const TerrainMap& map, int imageSize, SurveyMode mode) {
    if (imageSize < 64) imageSize = 64;
    Canvas cv(imageSize);
    const float worldSize = map.params.worldSize;
    const float origin = -worldSize * 0.5f;
    const float waterLevel = map.params.waterLevel;
    const float pxToWorld = worldSize / static_cast<float>(imageSize);

    // 光照方向：西北上方来光（世界 x 向右东、z 向南）
    auto hillShade = [&](float x, float z) {
        const float d = 4.0f;
        const float dhdx = (map.heightAt(x + d, z) - map.heightAt(x - d, z)) / (2.0f * d);
        const float dhdz = (map.heightAt(x, z + d) - map.heightAt(x, z - d)) / (2.0f * d);
        const float nx = -dhdx, ny = 1.0f, nz = -dhdz;
        const float len = std::sqrt(nx * nx + ny * ny + nz * nz);
        const float lx = -0.60f, ly = 0.78f, lz = -0.56f;
        const float llen = std::sqrt(lx * lx + ly * ly + lz * lz);
        const float ndotl = (nx * lx + ny * ly + nz * lz) / (len * llen);
        return std::clamp(0.45f + 0.75f * ndotl, 0.32f, 1.28f);
    };

    auto reliefColor = [](float aboveWater) {
        Color c;
        if (aboveWater < 4.0f) c = mixc({112, 168, 98}, {140, 178, 102}, aboveWater / 4.0f);
        else if (aboveWater < 24.0f) c = mixc({140, 178, 102}, {178, 172, 104}, (aboveWater - 4.0f) / 20.0f);
        else if (aboveWater < 60.0f) c = mixc({178, 172, 104}, {158, 132, 98}, (aboveWater - 24.0f) / 36.0f);
        else if (aboveWater < 115.0f) c = mixc({158, 132, 98}, {138, 122, 112}, (aboveWater - 60.0f) / 55.0f);
        else c = mixc({138, 122, 112}, {236, 236, 240}, std::min(1.0f, (aboveWater - 115.0f) / 65.0f));
        return c;
    };

    auto landClassColor = [](LandClass cls, float aboveWater) {
        switch (cls) {
            case LandClass::Water: {
                const float depth = std::min(1.0f, std::max(0.0f, -aboveWater) / 2.8f);
                return mixc({86, 172, 204}, {28, 82, 146}, depth);
            }
            case LandClass::Riparian: return Color{206, 214, 164};   // 滨水缓冲：浅沙草色（滨江公园用地）
            case LandClass::FlatBuildable: return Color{108, 196, 104}; // 宜建平地：鲜绿
            case LandClass::GentleSlope: return Color{202, 214, 112};  // 缓坡：黄绿
            case LandClass::ModerateSlope: return Color{222, 164, 96}; // 中坡：橙黄
            case LandClass::SteepRock: return Color{126, 116, 112};   // 陡坡/裸岩：岩灰
        }
        return Color{0, 0, 0};
    };

    for (int py = 0; py < imageSize; ++py) {
        const float z = origin + (static_cast<float>(py) + 0.5f) * pxToWorld;
        for (int px = 0; px < imageSize; ++px) {
            const float x = origin + (static_cast<float>(px) + 0.5f) * pxToWorld;
            const float h = map.heightAt(x, z);
            const float above = h - waterLevel;
            const float slope = map.slopeDegAt(x, z);
            const float shade = hillShade(x, z);

            Color c;
            if (above < 0.12f) {
                c = landClassColor(LandClass::Water, above);
                // 水面细微波光纹理，保持河道清晰
                const float wave = 0.97f + 0.03f * std::sin(x * 0.09f + z * 0.05f);
                c = scalec(c, wave);
            } else {
                if (mode == SurveyMode::Composite) {
                    // 用连续双线性插值的高程与坡度做分类（不查最近邻 classAt 表，杜绝网格行 round 跳变伪影）
                    auto slopeBi = [&](float sx, float sz) {
                        const float cell = map.params.cellSize;
                        const float gx = std::clamp((sx - map.originX) / cell, 0.0f, static_cast<float>(map.cols - 1));
                        const float gz = std::clamp((sz - map.originZ) / cell, 0.0f, static_cast<float>(map.rows - 1));
                        const int x0 = static_cast<int>(gx), z0 = static_cast<int>(gz);
                        const int x1 = std::min(map.cols - 1, x0 + 1), z1 = std::min(map.rows - 1, z0 + 1);
                        const float fx = gx - x0, fz = gz - z0;
                        const float a = map.slopeDeg[static_cast<size_t>(z0 * map.cols + x0)];
                        const float b = map.slopeDeg[static_cast<size_t>(z0 * map.cols + x1)];
                        const float cc = map.slopeDeg[static_cast<size_t>(z1 * map.cols + x0)];
                        const float d = map.slopeDeg[static_cast<size_t>(z1 * map.cols + x1)];
                        return (a + (b - a) * fx) * (1.0f - fz) + (cc + (d - cc) * fx) * fz;
                    };
                    auto clsFrom = [&](float hh, float sl) {
                        const float ab = hh - waterLevel;
                        if (ab < 1.6f) return LandClass::Riparian;
                        if (sl < 4.5f && ab <= 28.0f) return LandClass::FlatBuildable;
                        if (sl < 11.0f && ab <= 52.0f) return LandClass::GentleSlope;
                        if (sl < 20.0f && ab <= 85.0f) return LandClass::ModerateSlope;
                        return LandClass::SteepRock;
                    };
                    const float offs[4] = {-1.0f, 1.0f, -1.0f, 1.0f};
                    const float offsZ[4] = {-1.0f, -1.0f, 1.0f, 1.0f};
                    int rSum = 0, gSum = 0, bSum = 0;
                    for (int k = 0; k < 4; ++k) {
                        const float hh = map.heightAt(x + offs[k], z + offsZ[k]);
                        const Color sc = landClassColor(clsFrom(hh, slopeBi(x + offs[k], z + offsZ[k])), hh - waterLevel);
                        rSum += sc.r; gSum += sc.g; bSum += sc.b;
                    }
                    c = Color{static_cast<uint8_t>(rSum / 4), static_cast<uint8_t>(gSum / 4), static_cast<uint8_t>(bSum / 4)};
                    c = scalec(c, 0.72f + 0.30f * (shade - 0.45f));
                } else {
                    c = reliefColor(above);
                    if (slope > 26.0f) c = mixc(c, {120, 110, 105}, std::min(0.6f, (slope - 26.0f) / 30.0f));
                    c = scalec(c, shade);
                    // 等高线：20m 一级、100m 加粗加深（仅陆域）
                    const int band = static_cast<int>(std::floor(h / 20.0f));
                    const float frac20 = h / 20.0f - static_cast<float>(band);
                    const float frac100 = h / 100.0f - std::floor(h / 100.0f);
                    const float lineW = std::max(0.012f, pxToWorld * slope * 0.018f);
                    if (frac20 < lineW || frac20 > 1.0f - lineW) c = mixc(c, {62, 56, 50}, 0.22f);
                    if (frac100 < lineW * 1.2f || frac100 > 1.0f - lineW * 1.2f) c = mixc(c, {50, 44, 38}, 0.34f);
                }
            }
            cv.put(px, py, c);
        }
    }

    // 推荐主城选址框（金虚线 + 标注）
    const float sx0 = (map.recommendedSite.centerX - map.recommendedSite.halfSize - origin) / worldSize * imageSize;
    const float sz0 = (map.recommendedSite.centerZ - map.recommendedSite.halfSize - origin) / worldSize * imageSize;
    const float sw = (map.recommendedSite.halfSize * 2.0f) / worldSize * imageSize;
    cv.rectBorder(static_cast<int>(sx0) - 2, static_cast<int>(sz0) - 2, static_cast<int>(sw) + 4, static_cast<int>(sw) + 4,
                  3, {60, 46, 20});
    cv.rectBorder(static_cast<int>(sx0), static_cast<int>(sz0), static_cast<int>(sw), static_cast<int>(sw),
                  2, {255, 214, 74}, true);
    {
        char label[64];
        std::snprintf(label, sizeof(label), "CITY SITE %dM", static_cast<int>(map.recommendedSite.halfSize * 2.0f + 0.5f));
        cv.textBadge(static_cast<int>(sx0) + 10, static_cast<int>(sz0) + 10, label, 2, {255, 224, 96}, {38, 32, 20});
    }

    // 左上：图例与种子面板
    const int panelW = std::max(290, imageSize / 4), panelX = 22, panelY = 22;
    const int rowH = 28;
    const int panelH = 112 + 6 * rowH;
    cv.rectFill(panelX - 2, panelY - 2, panelW + 4, panelH + 4, {236, 234, 224});
    cv.rectFill(panelX, panelY, panelW, panelH, {30, 36, 44});
    {
        char title[64];
        std::snprintf(title, sizeof(title), "SEED %u", map.params.seed);
        cv.text(panelX + 14, panelY + 12, "NATURE BASE MAP", 2, {246, 232, 170});
        cv.text(panelX + 14, panelY + 34, title, 2, {210, 220, 230});
        cv.text(panelX + 14, panelY + 56, mode == SurveyMode::Composite ? "MODE: LAND USE" : "MODE: RELIEF", 2, {160, 200, 180});
    }
    {
        struct LegendItem { Color color; const char* name; };
        const Color waterSwatch = landClassColor(LandClass::Water, -2.0f);
        LegendItem itemsLand[] = {
            {waterSwatch, "WATER"},
            {landClassColor(LandClass::Riparian, 0.0f), "RIPARIAN"},
            {landClassColor(LandClass::FlatBuildable, 0.0f), "FLAT BUILD"},
            {landClassColor(LandClass::GentleSlope, 0.0f), "SLOPE 4-11"},
            {landClassColor(LandClass::ModerateSlope, 0.0f), "SLOPE11-20"},
            {landClassColor(LandClass::SteepRock, 0.0f), "STEEP/ROCK"},
        };
        LegendItem itemsRelief[] = {
            {waterSwatch, "WATER"},
            {reliefColor(2.0f), "ELEV 0-4M"},
            {reliefColor(14.0f), "ELEV 4-24M"},
            {reliefColor(42.0f), "ELEV24-60"},
            {reliefColor(90.0f), "ELEV 60-115"},
            {reliefColor(160.0f), "ELEV 115M"},
        };
        const LegendItem* items = (mode == SurveyMode::Composite) ? itemsLand : itemsRelief;
        for (int i = 0; i < 6; ++i) {
            const int y = panelY + 86 + i * rowH;
            Color c = items[i].color;
            cv.rectFill(panelX + 14, y, 24, 16, c);
            cv.rectBorder(panelX + 14, y, 24, 16, 1, {220, 224, 228});
            cv.text(panelX + 48, y + 2, items[i].name, 2, {232, 236, 240});
        }
    }

    // 右上：指北针 N（图上为 -Z 方向）
    {
        const int nx = imageSize - 68, ny = 36;
        cv.rectFill(nx - 22, ny - 16, 64, 92, {30, 36, 44});
        cv.text(nx + 4, ny - 8, "N", 3, {246, 236, 200});
        for (int row = 0; row < 40; ++row) {
            const int halfW = row / 2;
            for (int dx = -halfW; dx <= halfW; ++dx) cv.put(nx + 12 + dx, ny + 30 + row, {245, 224, 110});
        }
    }

    // 左下：500m 黑白比例尺（5 段 × 100m）
    {
        const float barWorld = 500.0f;
        const int barPx = static_cast<int>(std::round(barWorld / pxToWorld));
        const int bx = 26, by = imageSize - 58, segW = barPx / 5;
        cv.rectFill(bx - 12, by - 34, barPx + 24, 58, {30, 36, 44});
        cv.text(bx, by - 28, "SCALE 500M", 2, {230, 234, 238});
        for (int s = 0; s < 5; ++s) {
            Color c = (s % 2 == 0) ? Color{242, 242, 242} : Color{52, 56, 62};
            cv.rectFill(bx + s * segW, by, segW, 10, c);
        }
        cv.rectBorder(bx, by, barPx, 10, 1, {240, 240, 240});
    }

    return cv.img;
}

void saveSurveyPng(const std::string& path, const SurveyImage& img) {
    if (img.width <= 0 || img.height <= 0 ||
        img.rgb.size() != static_cast<size_t>(img.width) * static_cast<size_t>(img.height) * 3) {
        throw std::runtime_error("保存 PNG 失败：图像缓冲尺寸不合法");
    }
    // 1. 拼 PNG 原始扫描流（每行前加 filter=0 字节）
    const size_t rowBytes = static_cast<size_t>(img.width) * 3 + 1;
    std::vector<uint8_t> raw(rowBytes * static_cast<size_t>(img.height));
    for (int y = 0; y < img.height; ++y) {
        uint8_t* dst = raw.data() + static_cast<size_t>(y) * rowBytes;
        dst[0] = 0; // None filter
        const uint8_t* src = img.rgb.data() + static_cast<size_t>(y) * static_cast<size_t>(img.width) * 3;
        std::copy(src, src + static_cast<size_t>(img.width) * 3, dst + 1);
    }

    // 2. 封装 zlib 流（0x78 0x01 头 + 不压缩 stored 块 + Adler32）
    std::vector<uint8_t> zlib;
    zlib.reserve(raw.size() + raw.size() / 65535 * 5 + 16);
    zlib.push_back(0x78); zlib.push_back(0x01);
    uint32_t s1 = 1, s2 = 0;
    size_t pos = 0;
    while (pos < raw.size()) {
        const size_t chunk = std::min<size_t>(65535, raw.size() - pos);
        const bool last = (pos + chunk == raw.size());
        zlib.push_back(last ? 0x01 : 0x00); // BFINAL + BTYPE=00
        const uint16_t len = static_cast<uint16_t>(chunk);
        const uint16_t nlen = static_cast<uint16_t>(~len);
        zlib.push_back(static_cast<uint8_t>(len & 0xFF));
        zlib.push_back(static_cast<uint8_t>((len >> 8) & 0xFF));
        zlib.push_back(static_cast<uint8_t>(nlen & 0xFF));
        zlib.push_back(static_cast<uint8_t>((nlen >> 8) & 0xFF));
        zlib.insert(zlib.end(), raw.begin() + static_cast<ptrdiff_t>(pos), raw.begin() + static_cast<ptrdiff_t>(pos + chunk));
        for (size_t i = 0; i < chunk; ++i) {
            s1 = (s1 + raw[pos + i]) % 65521u;
            s2 = (s2 + s1) % 65521u;
        }
        pos += chunk;
    }
    writeBE32(zlib, (s2 << 16) | s1);

    // 3. 拼 PNG 容器：签名 + IHDR + IDAT + IEND
    std::vector<uint8_t> png = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    std::vector<uint8_t> ihdr;
    writeBE32(ihdr, static_cast<uint32_t>(img.width));
    writeBE32(ihdr, static_cast<uint32_t>(img.height));
    ihdr.push_back(8); // 位深 8
    ihdr.push_back(2); // RGB truecolor
    ihdr.push_back(0); ihdr.push_back(0); ihdr.push_back(0); // deflate / 0 filter / 无隔行
    appendChunk(png, "IHDR", ihdr);
    appendChunk(png, "IDAT", zlib);
    appendChunk(png, "IEND", {});

    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) throw std::runtime_error("无法打开输出 PNG 文件：" + path);
    const size_t written = std::fwrite(png.data(), 1, png.size(), f);
    std::fclose(f);
    if (written != png.size()) throw std::runtime_error("写入 PNG 不完整：" + path);
}

} // namespace riverworld::terrain
