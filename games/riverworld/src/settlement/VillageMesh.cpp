#include "VillageMesh.h"

#include <algorithm>
#include <array>
#include <cmath>

#include <glm/geometric.hpp>

#include "../world/MeshBuilder.h"

namespace riverworld::village {
namespace {

    constexpr float kPi = 3.14159265358979323846f;

    glm::vec3 rotY(const glm::vec3& p, float radians) {
        const float c = std::cos(radians), s = std::sin(radians);
        return {p.x * c + p.z * s, p.y, -p.x * s + p.z * c};
    }

    void appendHouse(MeshBuilder& dst, const MeshBuilder& src, const HouseLot& h) {
        const int base = static_cast<int>(dst.vertices.size());
        const float yaw = h.yawDeg * kPi / 180.0f;
        const glm::vec3 center(h.x, h.y, h.z);
        for (const auto& v : src.vertices) {
            Vertex3D w = v;
            w.pos = rotY(v.pos * h.scale, yaw) + center;
            w.normal = rotY(v.normal, yaw);
            dst.vertices.push_back(w);
        }
        for (const auto& t : src.indices) {
            dst.indices.emplace_back(t.x + base, t.y + base, t.z + base);
        }
    }

    void addGroundStrip(MeshBuilder& mb, const terrain::TerrainMap& map,
                        float x0, float z0, float x1, float z1, float width, const glm::vec4& color) {
        const float vx = x1 - x0, vz = z1 - z0;
        const float len = std::hypot(vx, vz);
        if (len < 0.01f) return;
        const glm::vec2 side(-vz / len * width * 0.5f, vx / len * width * 0.5f);
        const glm::vec3 a(x0 + side.x, map.heightAt(x0 + side.x, z0 + side.y) + 0.10f, z0 + side.y);
        const glm::vec3 b(x0 - side.x, map.heightAt(x0 - side.x, z0 - side.y) + 0.10f, z0 - side.y);
        const glm::vec3 c(x1 - side.x, map.heightAt(x1 - side.x, z1 - side.y) + 0.10f, z1 - side.y);
        const glm::vec3 d(x1 + side.x, map.heightAt(x1 + side.x, z1 + side.y) + 0.10f, z1 + side.y);
        mb.addQuad(a, b, c, d, {0, 1, 0}, color);
    }

    MeshBuilder makeHouse(const HouseLot& lot) {
        MeshBuilder mb;
        const std::array<glm::vec4, 4> walls{
            glm::vec4(0.78f, 0.67f, 0.48f, 1.0f), glm::vec4(0.84f, 0.77f, 0.61f, 1.0f),
            glm::vec4(0.68f, 0.74f, 0.62f, 1.0f), glm::vec4(0.82f, 0.64f, 0.47f, 1.0f)};
        const std::array<glm::vec4, 4> roofs{
            glm::vec4(0.48f, 0.20f, 0.13f, 1.0f), glm::vec4(0.24f, 0.32f, 0.34f, 1.0f),
            glm::vec4(0.42f, 0.28f, 0.17f, 1.0f), glm::vec4(0.38f, 0.18f, 0.14f, 1.0f)};
        const bool shop = lot.usage == "杂货铺";
        const bool woodwork = lot.usage == "木工坊";
        const bool smith = lot.usage == "铁匠铺";
        const bool tea = lot.usage == "茶馆";
        const bool granary = lot.usage == "粮仓";
        const bool clinic = lot.usage == "诊所";
        const bool clothShop = lot.usage == "布庄";
        const bool inn = lot.usage == "客栈";
        const bool restaurant = lot.usage == "餐馆";
        const bool tradeHouse = lot.usage == "货行";
        const bool stationery = lot.usage == "纸笔铺";
        const bool warehouse = lot.usage == "仓库";
        glm::vec4 wall = walls[static_cast<size_t>(lot.variant)];
        glm::vec4 roof = roofs[static_cast<size_t>(lot.variant)];
        if (smith) { wall = {0.34f, 0.35f, 0.34f, 1.0f}; roof = {0.19f, 0.22f, 0.23f, 1.0f}; }
        if (clinic) wall = {0.86f, 0.88f, 0.80f, 1.0f};
        if (granary) { wall = {0.57f, 0.43f, 0.25f, 1.0f}; roof = {0.35f, 0.24f, 0.15f, 1.0f}; }
        if (clothShop) { wall = {0.80f, 0.68f, 0.62f, 1.0f}; roof = {0.40f, 0.24f, 0.37f, 1.0f}; }
        if (inn) { wall = {0.77f, 0.62f, 0.43f, 1.0f}; roof = {0.43f, 0.20f, 0.13f, 1.0f}; }
        if (tradeHouse) { wall = {0.82f, 0.77f, 0.62f, 1.0f}; roof = {0.19f, 0.35f, 0.36f, 1.0f}; }
        if (stationery) { wall = {0.69f, 0.76f, 0.67f, 1.0f}; roof = {0.29f, 0.25f, 0.34f, 1.0f}; }
        if (warehouse) { wall = {0.48f, 0.49f, 0.45f, 1.0f}; roof = {0.26f, 0.29f, 0.30f, 1.0f}; }
        const glm::vec4 stone(0.42f, 0.41f, 0.36f, 1.0f);
        const glm::vec4 timber(0.28f, 0.18f, 0.10f, 1.0f);
        const glm::vec4 glass(0.16f, 0.28f, 0.31f, 1.0f);

        // 不同用途先改变体量，而不是只换颜色。
        float w = 8.0f, d = 7.0f, h = 4.7f + 0.25f * static_cast<float>(lot.variant % 2), rh = 2.35f;
        float baseY = granary ? 0.88f : 0.30f;
        if (shop) { w = 8.8f; h = 5.0f; }
        if (woodwork) { w = 10.5f; d = 8.0f; h = 3.75f; rh = 1.85f; roof = {0.38f, 0.25f, 0.14f, 1.0f}; }
        if (smith) { w = 8.5f; h = 4.25f; rh = 2.05f; }
        if (tea) h = 6.0f;
        if (granary) { w = 7.2f; d = 8.2f; h = 4.15f; }
        if (inn) { w = 10.0f; d = 8.0f; h = 7.0f; rh = 2.2f; }
        if (restaurant) { w = 10.0f; h = 4.8f; }
        if (tradeHouse || stationery) { w = 9.0f; h = 5.1f; }
        if (clothShop) { w = 10.0f; h = 5.1f; }
        if (warehouse) { w = 11.0f; d = 10.0f; h = 5.2f; rh = 1.5f; }
        mb.addBox({0, baseY * 0.5f, 0}, {w + 0.6f, baseY, d + 0.6f}, stone);
        mb.addBox({0, baseY + h * 0.5f, 0}, {w, h, d}, wall);
        for (float x : {-w * 0.5f + 0.12f, 0.0f, w * 0.5f - 0.12f}) {
            mb.addBox({x, baseY + h * 0.5f, d * 0.5f + 0.035f}, {0.16f, h, 0.10f}, timber);
        }
        mb.addBox({0, baseY + 1.12f, d * 0.5f + 0.10f}, {1.25f, 2.25f, 0.16f}, timber);
        for (float x : {-w * 0.30f, w * 0.30f}) {
            if (!warehouse) {
                mb.addBox({x, baseY + 1.75f, d * 0.5f + 0.09f}, {shop ? 1.65f : 1.25f, shop ? 1.55f : 1.25f, 0.13f}, glass);
                if (!woodwork && !granary) mb.addBox({x, baseY + 3.50f, d * 0.5f + 0.09f}, {1.10f, 0.95f, 0.13f}, glass);
            }
        }
        if (inn) {
            // 两层客栈用成排高窗拉开与普通民居的尺度差异。
            for (int i = -2; i <= 2; ++i) {
                mb.addBox({static_cast<float>(i) * w * 0.18f, baseY + 5.45f, d * 0.5f + 0.10f},
                          {1.05f, 1.10f, 0.14f}, glass);
            }
        }
        if (granary) {
            for (int i = 0; i < 3; ++i) mb.addBox({0, 0.18f + 0.18f * i, d * 0.5f + 0.75f + 0.45f * i}, {2.1f, 0.22f, 0.65f}, stone);
        }

        const float ex = w * 0.5f + 0.48f, ez = d * 0.5f + 0.48f, ey = baseY + h;
        const glm::vec3 lf(-ex, ey, ez), rf(ex, ey, ez), lb(-ex, ey, -ez), rb(ex, ey, -ez);
        const glm::vec3 tf(0, ey + rh, ez), tb(0, ey + rh, -ez);
        mb.addQuad(lf, tf, tb, lb, glm::normalize(glm::vec3(-rh, ex, 0)), roof);
        mb.addQuad(tf, rf, rb, tb, glm::normalize(glm::vec3(rh, ex, 0)), roof);
        mb.addTri({-w * 0.5f, ey, d * 0.5f}, {w * 0.5f, ey, d * 0.5f}, {0, ey + rh, d * 0.5f}, {0, 0, 1}, wall);
        mb.addTri({w * 0.5f, ey, -d * 0.5f}, {-w * 0.5f, ey, -d * 0.5f}, {0, ey + rh, -d * 0.5f}, {0, 0, -1}, wall);
        mb.addBox({2.25f, ey + (smith ? 1.15f : rh * 0.72f), -1.25f},
                  {smith ? 1.05f : 0.68f, smith ? 3.5f : 1.75f, smith ? 1.05f : 0.68f}, stone);

        const float front = d * 0.5f;
        if (shop) {
            // 红白条纹店棚、大店窗、门前货箱与货摊，和普通住宅一眼区分。
            for (int i = 0; i < 6; ++i) {
                mb.addBox({-2.25f + i * 0.90f, baseY + 2.45f, front + 0.72f}, {0.88f, 0.18f, 1.35f},
                          i % 2 == 0 ? glm::vec4(0.68f, 0.18f, 0.12f, 1.0f) : glm::vec4(0.88f, 0.81f, 0.62f, 1.0f));
            }
            for (int i = 0; i < 5; ++i) {
                const float x = -3.0f + static_cast<float>(i % 3) * 0.72f;
                const float y = baseY + 0.36f + static_cast<float>(i / 3) * 0.64f;
                mb.addBox({x, y, front + 1.85f}, {0.64f, 0.62f, 0.64f}, {0.48f, 0.32f, 0.16f, 1.0f});
            }
            mb.addBox({2.6f, baseY + 0.65f, front + 1.65f}, {2.2f, 0.85f, 1.0f}, {0.43f, 0.28f, 0.14f, 1.0f});
            mb.addBox({2.6f, baseY + 1.12f, front + 1.65f}, {2.3f, 0.12f, 1.1f}, {0.72f, 0.55f, 0.28f, 1.0f});
        } else if (woodwork) {
            // 单层宽工坊 + 门外长木料堆与锯木架。
            for (int i = 0; i < 6; ++i) {
                mb.addBox({-2.7f, baseY + 0.16f + 0.20f * i, front + 1.55f}, {3.8f, 0.16f, 0.38f},
                          i % 2 == 0 ? glm::vec4(0.52f, 0.34f, 0.16f, 1.0f) : glm::vec4(0.62f, 0.43f, 0.23f, 1.0f));
            }
            mb.addBox({2.9f, baseY + 0.85f, front + 1.65f}, {2.5f, 0.22f, 0.55f}, timber);
            for (float x : {1.95f, 3.85f}) {
                mb.addBox({x, baseY + 0.42f, front + 1.65f}, {0.20f, 0.85f, 0.45f}, timber);
            }
        } else if (smith) {
            // 锻造炉、亮炭火和铁砧，不靠文字也能识别铁匠铺。
            mb.addBox({-2.65f, baseY + 0.80f, front + 1.25f}, {1.8f, 1.6f, 1.35f}, {0.28f, 0.29f, 0.28f, 1.0f});
            mb.addBox({-2.65f, baseY + 1.62f, front + 1.25f}, {1.35f, 0.12f, 0.95f}, {0.95f, 0.30f, 0.06f, 1.0f});
            mb.addBox({2.45f, baseY + 0.38f, front + 1.45f}, {0.55f, 0.76f, 0.48f}, {0.20f, 0.22f, 0.23f, 1.0f});
            mb.addBox({2.45f, baseY + 0.85f, front + 1.45f}, {1.35f, 0.26f, 0.58f}, {0.15f, 0.17f, 0.18f, 1.0f});
        } else if (tea) {
            mb.addBox({0, baseY + 3.05f, front + 0.70f}, {w * 0.75f, 0.18f, 1.45f}, timber);
            mb.addBox({0, baseY + 3.80f, front + 1.35f}, {w * 0.75f, 0.14f, 0.14f}, timber);
            for (float x : {-w * 0.32f, w * 0.32f}) {
                mb.addCylinder({x, baseY + 1.90f, front + 0.55f}, 0.32f, 0.32f, 0.62f, 8, {0.72f, 0.15f, 0.09f, 1.0f}, true);
            }
        } else if (clinic) {
            const glm::vec4 green(0.12f, 0.48f, 0.30f, 1.0f);
            mb.addBox({0, baseY + 3.05f, front + 0.16f}, {1.65f, 1.65f, 0.18f}, {0.88f, 0.90f, 0.84f, 1.0f});
            mb.addBox({0, baseY + 3.05f, front + 0.28f}, {0.34f, 1.20f, 0.12f}, green);
            mb.addBox({0, baseY + 3.05f, front + 0.28f}, {1.20f, 0.34f, 0.12f}, green);
        } else if (inn) {
            // 两层客栈：通长阳台、栏杆与竖向挂牌。
            mb.addBox({0, baseY + 4.25f, front + 0.72f}, {w * 0.90f, 0.20f, 1.45f}, timber);
            mb.addBox({0, baseY + 4.95f, front + 1.38f}, {w * 0.90f, 0.14f, 0.14f}, timber);
            for (int i = -4; i <= 4; ++i) {
                mb.addBox({static_cast<float>(i) * w * 0.10f, baseY + 4.60f, front + 1.38f}, {0.12f, 0.75f, 0.12f}, timber);
            }
            mb.addBox({w * 0.52f, baseY + 4.2f, front + 0.20f}, {0.75f, 2.1f, 0.24f}, {0.62f, 0.20f, 0.12f, 1.0f});
        } else if (restaurant) {
            for (int i = 0; i < 7; ++i) {
                mb.addBox({-3.0f + static_cast<float>(i), baseY + 2.55f, front + 0.75f}, {0.96f, 0.20f, 1.45f},
                          i % 2 == 0 ? glm::vec4(0.80f, 0.37f, 0.12f, 1.0f) : glm::vec4(0.90f, 0.80f, 0.58f, 1.0f));
            }
            mb.addCylinder({w * 0.42f, baseY + 2.1f, front + 0.35f}, 0.36f, 0.36f, 0.65f, 8, {0.76f, 0.18f, 0.10f, 1.0f}, true);
        } else if (tradeHouse || stationery || clothShop) {
            const glm::vec4 accent = tradeHouse ? glm::vec4(0.12f, 0.43f, 0.39f, 1.0f)
                                                : (clothShop ? glm::vec4(0.48f, 0.24f, 0.40f, 1.0f)
                                                             : glm::vec4(0.28f, 0.25f, 0.48f, 1.0f));
            mb.addBox({0, baseY + 2.95f, front + 0.16f}, {w * 0.82f, 0.78f, 0.20f}, accent);
            if (tradeHouse) {
                // 货行用箱形标识与门前堆货区别于普通零售铺。
                mb.addBox({0, baseY + 2.95f, front + 0.29f}, {0.72f, 0.52f, 0.08f}, {0.78f, 0.61f, 0.32f, 1.0f});
                for (int i = 0; i < 3; ++i) {
                    mb.addBox({-2.4f + static_cast<float>(i) * 0.85f, baseY + 0.42f, front + 1.05f},
                              {0.76f, 0.76f, 0.76f}, {0.49f, 0.34f, 0.18f, 1.0f});
                }
            } else if (clothShop) {
                // 布庄用多色竖向布幅和条纹棚形成连续商业街立面。
                const std::array<glm::vec4, 3> clothColors{
                    glm::vec4(0.66f, 0.24f, 0.28f, 1.0f), glm::vec4(0.25f, 0.47f, 0.57f, 1.0f),
                    glm::vec4(0.78f, 0.62f, 0.24f, 1.0f)};
                for (int i = -1; i <= 1; ++i) {
                    mb.addBox({static_cast<float>(i) * 1.15f, baseY + 1.85f, front + 0.70f},
                              {0.82f, 2.0f, 0.16f}, clothColors[static_cast<size_t>(i + 1)]);
                }
                for (int i = 0; i < 7; ++i) {
                    mb.addBox({-3.0f + static_cast<float>(i), baseY + 2.55f, front + 0.72f},
                              {0.96f, 0.18f, 1.35f}, i % 2 == 0 ? accent : glm::vec4(0.84f, 0.76f, 0.62f, 1.0f));
                }
            } else {
                // 纸笔铺仍只是小商铺：三本不同高度的书脊形招牌。
                for (int i = -1; i <= 1; ++i) {
                    mb.addBox({static_cast<float>(i) * 0.40f, baseY + 2.95f, front + 0.29f},
                              {0.28f, 0.44f + 0.10f * static_cast<float>(i + 1), 0.08f},
                              i == 0 ? glm::vec4(0.86f, 0.69f, 0.30f, 1.0f) : glm::vec4(0.80f, 0.80f, 0.72f, 1.0f));
                }
            }
        } else if (warehouse) {
            mb.addBox({0, baseY + 1.75f, front + 0.12f}, {4.5f, 3.5f, 0.20f}, {0.23f, 0.27f, 0.28f, 1.0f});
            for (float y = 0.45f; y < 3.4f; y += 0.48f) {
                mb.addBox({0, baseY + y, front + 0.24f}, {4.35f, 0.07f, 0.08f}, {0.43f, 0.46f, 0.44f, 1.0f});
            }
            for (int i = 0; i < 4; ++i) {
                mb.addBox({-3.9f + static_cast<float>(i % 2) * 0.85f, baseY + 0.45f + static_cast<float>(i / 2) * 0.82f, front + 1.0f},
                          {0.78f, 0.78f, 0.78f}, {0.49f, 0.34f, 0.18f, 1.0f});
            }
        }
        return mb;
    }

    void addField(MeshBuilder& mb, const terrain::TerrainMap& map, const FieldLot& f) {
        constexpr float row = 4.0f;
        int index = 0;
        for (float z = f.z - f.halfLength; z < f.z + f.halfLength - 0.01f; z += row, ++index) {
            const float z1 = std::min(z + row - 0.35f, f.z + f.halfLength);
            const glm::vec4 color = index % 2 == 0 ? glm::vec4(0.34f, 0.28f, 0.13f, 1.0f)
                                                   : glm::vec4(0.43f, 0.48f, 0.20f, 1.0f);
            const float x0 = f.x - f.halfWidth, x1 = f.x + f.halfWidth;
            mb.addQuad({x0, map.heightAt(x0, z) + 0.08f, z}, {x1, map.heightAt(x1, z) + 0.08f, z},
                       {x1, map.heightAt(x1, z1) + 0.08f, z1}, {x0, map.heightAt(x0, z1) + 0.08f, z1},
                       {0, 1, 0}, color);
        }
    }

    void addBridge(MeshBuilder& mb, const BridgeLot& b) {
        if (b.kind == BridgeKind::Stone) {
            const glm::vec4 stone(0.49f, 0.49f, 0.45f, 1.0f);
            const glm::vec4 cap(0.62f, 0.60f, 0.53f, 1.0f);
            const glm::vec4 deck(0.36f, 0.38f, 0.37f, 1.0f);
            auto deckY = [&](float localX) {
                const float t = localX / b.halfLength;
                return b.deckY + b.archRise * (1.0f - t * t);
            };

            // 抛物线起拱：桥面、石栏和帽石共用同一高度函数，中央抬高且轮廓连续。
            constexpr int segments = 32;
            for (int i = 0; i < segments; ++i) {
                const float lx0 = -b.halfLength + 2.0f * b.halfLength * static_cast<float>(i) / segments;
                const float lx1 = -b.halfLength + 2.0f * b.halfLength * static_cast<float>(i + 1) / segments;
                const float x0 = b.x + lx0, x1 = b.x + lx1;
                const float y0 = deckY(lx0), y1 = deckY(lx1);
                const float midX = (lx0 + lx1) * 0.5f;
                const glm::vec3 up = glm::normalize(glm::vec3(2.0f * b.archRise * midX / (b.halfLength * b.halfLength), 1.0f, 0.0f));
                const float nearZ = b.z - b.width * 0.5f, farZ = b.z + b.width * 0.5f;
                mb.addQuad({x0, y0, nearZ}, {x0, y0, farZ}, {x1, y1, farZ}, {x1, y1, nearZ}, up, deck);
                mb.addQuad({x0, y0 - 0.68f, farZ}, {x0, y0 - 0.68f, nearZ},
                           {x1, y1 - 0.68f, nearZ}, {x1, y1 - 0.68f, farZ}, -up, stone);

                for (float side : {-1.0f, 1.0f}) {
                    const float z = b.z + side * (b.width * 0.5f - 0.28f);
                    const float z0 = z - 0.24f, z1 = z + 0.24f;
                    const glm::vec3 outward(0, 0, side);
                    // 侧壁同时形成拱圈和上部石栏；桥洞保持真正镂空，不再塞一整块桥身。
                    mb.addQuad({x0, y0 - 0.68f, z}, {x1, y1 - 0.68f, z},
                               {x1, y1 + 1.12f, z}, {x0, y0 + 1.12f, z}, outward, stone);
                    mb.addQuad({x0, y0 + 1.12f, z0}, {x1, y1 + 1.12f, z0},
                               {x1, y1 + 1.12f, z1}, {x0, y0 + 1.12f, z1}, up, cap);
                    mb.addQuad({x0, y0 - 0.68f, z0}, {x0, y0 - 0.68f, z1},
                               {x0, y0 + 1.12f, z1}, {x0, y0 + 1.12f, z0}, {-1, 0, 0}, stone);
                    mb.addQuad({x1, y1 - 0.68f, z1}, {x1, y1 - 0.68f, z0},
                               {x1, y1 + 1.12f, z0}, {x1, y1 + 1.12f, z1}, {1, 0, 0}, stone);
                }
            }
            for (float localX : {-60.0f, -24.0f, 24.0f, 60.0f}) {
                const float pierTop = deckY(localX) - 0.72f;
                const float pierBottom = b.deckY - 5.2f;
                const float height = std::max(0.5f, pierTop - pierBottom);
                mb.addBox({b.x + localX, pierBottom + height * 0.5f, b.z}, {2.8f, height, b.width - 0.8f}, stone);
                mb.addBox({b.x + localX, pierTop - 0.12f, b.z}, {3.8f, 0.34f, b.width - 0.3f}, cap);
            }
            return;
        }

        const glm::vec4 wood(0.40f, 0.27f, 0.15f, 1.0f);
        const glm::vec4 rail(0.27f, 0.17f, 0.09f, 1.0f);
        for (float x = -b.halfLength + 1.2f; x < b.halfLength; x += 2.4f) {
            mb.addBox({b.x + x, b.deckY, b.z}, {2.25f, 0.28f, b.width}, wood);
        }
        for (float side : {-1.0f, 1.0f}) {
            const float z = b.z + side * (b.width * 0.5f - 0.20f);
            mb.addBox({b.x, b.deckY + 1.15f, z}, {b.halfLength * 2.0f, 0.16f, 0.16f}, rail);
            for (float x = -b.halfLength; x <= b.halfLength + 0.1f; x += 7.75f) {
                mb.addBox({b.x + x, b.deckY + 0.60f, z}, {0.18f, 1.35f, 0.18f}, rail);
            }
        }
        for (float x : {-36.0f, -12.0f, 12.0f, 36.0f}) {
            mb.addBox({b.x + x, b.deckY - 2.6f, b.z}, {0.65f, 5.2f, 0.65f}, rail);
        }
    }

} // namespace

Mesh buildVillageMesh(const VillagePlan& plan, const terrain::TerrainMap& map) {
    MeshBuilder mb;
    const glm::vec4 dirt(0.52f, 0.43f, 0.28f, 1.0f);
    const glm::vec4 gravel(0.48f, 0.47f, 0.41f, 1.0f);
    const glm::vec4 paved(0.31f, 0.34f, 0.35f, 1.0f);
    const glm::vec4 path(0.60f, 0.51f, 0.34f, 1.0f);
    for (const auto& r : plan.roads) {
        const glm::vec4& color = r.surface == RoadSurface::Dirt ? dirt : (r.surface == RoadSurface::Gravel ? gravel : paved);
        addGroundStrip(mb, map, r.x0, r.z0, r.x1, r.z1, r.width, color);
    }
    for (const auto& h : plan.houses) {
        addGroundStrip(mb, map, h.x, h.z, h.roadX, h.roadZ, 1.8f, path);
        appendHouse(mb, makeHouse(h), h);
    }
    for (const auto& f : plan.fields) addField(mb, map, f);
    BridgeLot originalBridge;
    originalBridge.x = plan.bridgeX; originalBridge.z = plan.bridgeZ;
    originalBridge.halfLength = plan.bridgeHalfLength; originalBridge.width = plan.bridgeWidth;
    originalBridge.deckY = plan.bridgeDeckY; originalBridge.kind = plan.bridgeKind;
    originalBridge.id = plan.bridgeId;
    addBridge(mb, originalBridge);
    for (const auto& b : plan.additionalBridges) addBridge(mb, b);

    // 桥头井台：一个简单公共中心，后续演化可扩成集市广场。
    const float wellX = plan.bridgeX - 76.0f, wellZ = plan.bridgeZ + 22.0f;
    const float wellY = map.heightAt(wellX, wellZ);
    mb.addCylinder({wellX, wellY, wellZ}, 1.35f, 1.35f, 0.95f, 10, {0.46f, 0.45f, 0.39f, 1.0f}, false);
    mb.addCylinder({wellX, wellY + 0.76f, wellZ}, 0.95f, 0.95f, 0.06f, 10, {0.12f, 0.22f, 0.25f, 1.0f}, true);

    if (plan.stage >= 2) {
        // 同一口井扩成老集市；stage_3 扩大广场，但原四摊的位置绝不挪动。
        const float cx = wellX - 2.0f, cz = wellZ + 3.0f;
        const float hx = plan.stage >= 3 ? 34.0f : 24.0f;
        const float hz = plan.stage >= 3 ? 28.0f : 20.0f;
        mb.addQuad({cx - hx, map.heightAt(cx - hx, cz - hz) + 0.11f, cz - hz},
                   {cx + hx, map.heightAt(cx + hx, cz - hz) + 0.11f, cz - hz},
                   {cx + hx, map.heightAt(cx + hx, cz + hz) + 0.11f, cz + hz},
                   {cx - hx, map.heightAt(cx - hx, cz + hz) + 0.11f, cz + hz},
                   {0, 1, 0}, {0.48f, 0.46f, 0.39f, 1.0f});
        for (const auto& stall : plan.marketStalls) {
            const float sx = stall.x, sz = stall.z;
            const float sy = map.heightAt(sx, sz) + 0.15f;
            glm::vec4 cloth(0.62f, 0.25f, 0.15f, 1.0f);
            glm::vec4 ware(0.70f, 0.46f, 0.20f, 1.0f);
            if (stall.goods == "粮食") { cloth = {0.72f, 0.55f, 0.18f, 1.0f}; ware = {0.76f, 0.65f, 0.38f, 1.0f}; }
            else if (stall.goods == "果蔬") { cloth = {0.28f, 0.52f, 0.22f, 1.0f}; ware = {0.62f, 0.30f, 0.12f, 1.0f}; }
            else if (stall.goods == "布匹") { cloth = {0.48f, 0.28f, 0.55f, 1.0f}; ware = {0.30f, 0.48f, 0.60f, 1.0f}; }
            else if (stall.goods == "铁器" || stall.goods == "器具" || stall.goods == "木器") {
                cloth = {0.22f, 0.38f, 0.40f, 1.0f}; ware = {0.20f, 0.23f, 0.24f, 1.0f};
            } else if (stall.goods == "木材" || stall.goods == "纸笔") {
                cloth = {0.48f, 0.35f, 0.20f, 1.0f}; ware = {0.66f, 0.50f, 0.28f, 1.0f};
            }
            mb.addBox({sx, sy + 0.75f, sz}, {4.2f, 0.75f, 2.3f}, {0.35f, 0.24f, 0.14f, 1.0f});
            mb.addBox({sx, sy + 2.45f, sz}, {4.8f, 0.18f, 3.0f}, cloth);
            for (int j = 0; j < 3; ++j) {
                mb.addBox({sx - 1.15f + static_cast<float>(j) * 1.15f, sy + 1.30f, sz},
                          {0.72f, 0.34f + 0.10f * static_cast<float>(j % 2), 0.78f}, ware);
            }
            for (float dx : {-2.0f, 2.0f}) {
                for (float dz : {-1.1f, 1.1f}) mb.addBox({sx + dx, sy + 1.25f, sz + dz}, {0.12f, 2.5f, 0.12f}, {0.25f, 0.17f, 0.10f, 1.0f});
            }
        }
    }
    return mb.toPackedMesh();
}

} // namespace riverworld::village
