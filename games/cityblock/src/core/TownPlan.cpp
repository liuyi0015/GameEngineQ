#include "TownPlan.h"

#include <algorithm>

#include <cmath>
#include <initializer_list>

#include "../Config.h"

#include <cstdio>
#include <functional>
#include <stdexcept>

namespace city {
namespace {

    struct Palette { float r, g, b; };
    constexpr Palette kWarmCream{0.92f, 0.87f, 0.76f};
    constexpr Palette kIvory{0.95f, 0.92f, 0.85f};
    constexpr Palette kBrickRed{0.76f, 0.38f, 0.30f};
    constexpr Palette kTerracotta{0.86f, 0.52f, 0.36f};
    constexpr Palette kDustyRose{0.86f, 0.62f, 0.58f};
    constexpr Palette kSage{0.60f, 0.73f, 0.62f};
    constexpr Palette kTealWall{0.42f, 0.64f, 0.68f};
    constexpr Palette kButter{0.94f, 0.82f, 0.52f};
    constexpr Palette kSkyBlue{0.56f, 0.70f, 0.84f};
    constexpr Palette kLavender{0.70f, 0.64f, 0.80f};
    constexpr Palette kWarmStone{0.76f, 0.72f, 0.66f};
    constexpr Palette kSand{0.88f, 0.74f, 0.55f};
    constexpr Palette kMint{0.62f, 0.80f, 0.74f};
    constexpr Palette kCoral{0.90f, 0.56f, 0.44f};

    void addDecorBox(std::vector<ColoredBox>& out, float x, float z, float w, float h, float d,
                     float yBottom, Palette c) {
        Box3 b{x - w * 0.5f, yBottom, z - d * 0.5f, x + w * 0.5f, yBottom + h, z + d * 0.5f};
        out.push_back(ColoredBox{b, c.r, c.g, c.b, 1.0f});
    }

    // 手工街墙槽位：街墙线距街区中心 D=32m（路缘距中心 47m，门前留 4.6~5.5m 人行道）。
    // 角位 u=±32（仅允许放 North/South 侧避免角楼重复）配 iw=19；双联排 u=±10.5 配 iw≤17.5。
    // 该几何下任意两楼外轮廓最小间距 2.93m（大于单测要求的 1.5m），中心留出 3.7m 小巷直通内院。
    enum class SlotSide { North, South, West, East };

    struct LotSpec {
        float u, iw, id;
        int floors;
        FacadeStyle st;
        BuildingKind gk, uk;
        Palette wall, accent;
        bool prefabInterior = false;
    };

    struct Builder {
        CuratedTownPlan plan;
        bool shellOnly = false;
        uint32_t nextSeed = 100;

        void lot(float bcx, float bcz, SlotSide side, float alongOffset, float iw, float id,
                 int floors, FacadeStyle style, BuildingKind gk, BuildingKind uk,
                 Palette wall, Palette accent, uint32_t seed, bool prefabInterior = false) {
            BuildingSpec s{};
            float x = bcx, z = bcz;
            int rot = 0;
            constexpr float D = 32.0f;
            switch (side) {
                case SlotSide::North: z = bcz - D; rot = 2; x += alongOffset; break; // 正门面 -Z
                case SlotSide::South: z = bcz + D; rot = 0; x += alongOffset; break; // 正门面 +Z
                case SlotSide::West:  x = bcx - D; rot = 1; z += alongOffset; break; // 正门面 -X
                case SlotSide::East:  x = bcx + D; rot = 3; z += alongOffset; break; // 正门面 +X
            }
            s.cx = x; s.cz = z; s.iw = iw; s.id = id; s.rot = rot;
            s.floors = floors; s.groundKind = gk; s.upperKind = uk;
            s.wallR = wall.r; s.wallG = wall.g; s.wallB = wall.b;
            s.accentR = accent.r; s.accentG = accent.g; s.accentB = accent.b;
            s.facadeStyle = style; s.seed = seed; s.uid = 900000 + (nextSeed++ * 37u);
            s.prefabInterior = prefabInterior;
            s.shellOnly = shellOnly;
            plan.buildings.push_back(generateBuilding(s));
        }

        void rowSide(float bcx, float bcz, SlotSide side, std::initializer_list<LotSpec> lots) {
            for (const auto& r : lots) {
                lot(bcx, bcz, side, r.u, r.iw, r.id, r.floors, r.st, r.gk, r.uk, r.wall, r.accent, nextSeed++, r.prefabInterior);
            }
        }

        void tree(float x, float z, float sc, Palette leaf, int kind) {
            plan.trees.push_back(TreeDef{x, z, sc, leaf.r, leaf.g, leaf.b, kind});
        }

        // 内院四块草坪（位于 |u|∈[3.2,18.8]，严格避开 3.7m 中心小巷与内楼墙面 ≥21.6m）
        void lawnQuadrants(float bcx, float bcz, uint32_t seed) {
            for (int i = 0; i < 4; ++i) {
                const float lx = bcx + (i < 2 ? -11.0f : 11.0f);
                const float lz = bcz + ((i % 2 == 0) ? -11.0f : 11.0f);
                const float t = static_cast<float>((seed + static_cast<uint32_t>(i * 7)) % 5u) * 0.012f;
                addDecorBox(plan.decorBoxes, lx, lz, 15.4f, 0.026f, 15.4f, SIDEWALK_Y - 0.006f,
                            {0.37f + t, 0.60f + t * 0.5f, 0.33f});
            }
        }

        void gardenCourtyard(float bcx, float bcz, Palette flower, uint32_t seed) {
            lawnQuadrants(bcx, bcz, seed);
            const float corners[4][2] = {{-11.2f, -11.2f}, {11.2f, -11.2f}, {-11.2f, 11.2f}, {11.2f, 11.2f}};
            for (int i = 0; i < 4; ++i) {
                const float fx = bcx + corners[i][0], fz = bcz + corners[i][1];
                addDecorBox(plan.decorBoxes, fx, fz, 4.6f, 0.34f, 3.2f, SIDEWALK_Y, {0.42f, 0.30f, 0.22f});
                addDecorBox(plan.decorBoxes, fx, fz, 4.2f, 0.22f, 2.8f, SIDEWALK_Y + 0.34f, {0.26f, 0.50f, 0.28f});
                for (int k = -1; k <= 1; ++k) {
                    Palette fc = (k == 0) ? flower : Palette{0.98f, 0.85f, 0.38f};
                    addDecorBox(plan.glowBoxes, fx + k * 1.25f, fz, 0.55f, 0.35f, 0.55f,
                                SIDEWALK_Y + 0.56f, {fc.r * 0.9f, fc.g * 0.9f, fc.b * 0.9f});
                }
            }
            for (int i = 0; i < 4; ++i) {
                const float bx = bcx + (i < 2 ? -17.5f : 17.5f), bz = bcz + (i % 2 == 0 ? -6.0f : 6.0f);
                addDecorBox(plan.decorBoxes, bx, bz, 0.55f, 0.45f, 2.4f, SIDEWALK_Y, {0.24f, 0.20f, 0.18f});
                addDecorBox(plan.decorBoxes, bx, bz, 0.62f, 0.12f, 2.5f, SIDEWALK_Y + 0.45f, {0.64f, 0.42f, 0.24f});
                addDecorBox(plan.decorBoxes, bx + (bx < bcx ? -0.25f : 0.25f), bz, 0.12f, 0.55f, 2.5f,
                            SIDEWALK_Y + 0.50f, {0.64f, 0.42f, 0.24f});
            }
        }

        void streetTreesAroundBlock(float bcx, float bcz, uint32_t seed) {
            const Palette leafs[4] = {
                {0.34f, 0.55f, 0.30f}, {0.92f, 0.74f, 0.22f}, // 深绿 / 银杏金黄
                {0.84f, 0.42f, 0.26f}, {0.26f, 0.46f, 0.34f}  // 暖橙枫 / 墨绿
            };
            // 种在路缘树池带（距街区中心 ±44.6m），避开路口与中心小巷口（|u| 最小 13m）
            const float offsets[8] = {-36.0f, -26.0f, -16.5f, -13.5f, 13.5f, 16.5f, 26.0f, 36.0f};
            for (int i = 0; i < 8; ++i) {
                const float t = offsets[i];
                const uint32_t h1 = seed * 13u + static_cast<uint32_t>(i * 29);
                const uint32_t h2 = seed * 17u + static_cast<uint32_t>(i * 41);
                Palette lp = leafs[h1 % 4u], lp2 = leafs[h2 % 4u];
                const float sc1 = 0.86f + 0.06f * static_cast<float>(h1 % 4u);
                const float sc2 = 0.86f + 0.06f * static_cast<float>(h2 % 4u);
                const int k1 = (lp.r > 0.85f && lp.g > 0.65f) ? 2 : (static_cast<int>(h1 % 3u) == 0 ? 1 : 0);
                const int k2 = (lp2.r > 0.85f && lp2.g > 0.65f) ? 2 : (static_cast<int>(h2 % 3u) == 0 ? 1 : 0);
                tree(bcx + t, bcz - 44.6f, sc1, lp, k1);
                tree(bcx + t, bcz + 44.6f, sc2, lp2, k2);
                tree(bcx - 44.6f, bcz + t, sc1 * 0.96f, lp, k1);
                tree(bcx + 44.6f, bcz + t, sc2 * 1.04f, lp2, k2);
            }
        }

        void parkBlock(float bcx, float bcz, uint32_t seed, bool ginkgoDominant, bool withFountain) {
            // 四块草坪全部收在 ±18.8m 内庭院里，绝不伸进外圈楼体
            lawnQuadrants(bcx, bcz, seed);
            addDecorBox(plan.decorBoxes, bcx, bcz, 40.0f, 0.03f, 3.4f, SIDEWALK_Y + 0.004f, {0.86f, 0.80f, 0.68f});
            addDecorBox(plan.decorBoxes, bcx, bcz, 3.4f, 0.03f, 40.0f, SIDEWALK_Y + 0.004f, {0.86f, 0.80f, 0.68f});
            // 内院树阵：坐标取 {±9.5, ±15.5} 网格，避开十字路（半宽1.7m）与中心喷泉，最大 |u|=15.5 小于内墙 21.6m
            const float g[4] = {-15.5f, -9.5f, 9.5f, 15.5f};
            int n = 0;
            for (float tx0 : g) {
                for (float tz0 : g) {
                    if (std::fabs(tx0) < 12.0f && std::fabs(tz0) < 12.0f) continue; // 留出中心广场空档
                    const Palette c = ginkgoDominant ? ((n % 4 != 3) ? Palette{0.96f, 0.77f, 0.24f} : Palette{0.90f, 0.52f, 0.56f})
                                                     : ((n % 3 != 0) ? Palette{0.93f, 0.56f, 0.64f} : Palette{0.34f, 0.58f, 0.34f});
                    tree(bcx + tx0, bcz + tz0, 1.0f + 0.08f * static_cast<float>((seed + n) % 4u), c,
                         ginkgoDominant ? 2 : ((n % 4 == 0) ? 0 : 3));
                    ++n;
                }
            }
            for (float t : {-15.0f, -5.5f, 5.5f, 15.0f}) {
                plan.lamps.push_back({bcx + t, bcz - 3.4f, 0.88f});
                plan.lamps.push_back({bcx + 3.4f, bcz + t, 0.88f});
            }
            if (withFountain) {
                plan.fountains.push_back(FountainDef{bcx, bcz, 3.8f});
                plan.siteObstacles.push_back(AABB{bcx - 4.0f, bcz - 4.0f, bcx + 4.0f, bcz + 4.0f});
            }
        }
    };

} // namespace

namespace {

CuratedTownPlan generateTown(bool shellOnly, int onlySx, int onlySz, bool skeletonOnly) {
    if ((onlySx < 0) != (onlySz < 0)) throw std::invalid_argument("街区流式生成必须同时指定 sx/sz");
    if (onlySx >= 0 && (onlySx > citycfg::TOWN_GRID_BLOCKS || onlySz > citycfg::TOWN_GRID_BLOCKS))
        throw std::out_of_range("街区流式生成坐标越界");
    Builder B{};
    B.shellOnly = shellOnly;

    const Palette gold{1.0f, 0.78f, 0.30f}, redSign{0.88f, 0.26f, 0.22f}, tealSign{0.16f, 0.62f, 0.64f},
                 woodSign{0.48f, 0.26f, 0.18f}, blueSign{0.22f, 0.44f, 0.78f}, pinkSign{0.88f, 0.42f, 0.56f};

    using Side = SlotSide;
    using FS = FacadeStyle;
    using BK = BuildingKind;
    constexpr Palette stoneGray{0.34f, 0.42f, 0.52f}, glassBlue{0.50f, 0.58f, 0.70f}, brickDeep{0.68f, 0.33f, 0.26f};
    constexpr Palette brickWarm{0.80f, 0.44f, 0.30f}, brickDark{0.58f, 0.30f, 0.26f}, loftRust{0.72f, 0.40f, 0.32f};


    // 模板 0（原 bi=0, bj=0）：北坡洋房别墅区：坡顶洋房与阳台公寓混排
    const auto tpl0 = [&](float cx, float cz, uint32_t sd) {
        B.rowSide(cx, cz, Side::North, {
            {-32, 19, 19.5f, 3, FS::TownhouseGable, BK::Cafe, BK::Apartment, kIvory, redSign},
            {-10.5f, 17, 20, 2, FS::TownhouseGable, BK::Cafe, BK::Apartment, kButter, woodSign},
            {10.5f, 16.5f, 19.5f, 4, FS::BalconyApartment, BK::Shop, BK::Apartment, kDustyRose, tealSign},
            {32, 19, 20.5f, 3, FS::TownhouseGable, BK::Cafe, BK::Apartment, kSage, blueSign},
        });
        B.rowSide(cx, cz, Side::South, {
            {-32, 19, 20, 4, FS::BalconyApartment, BK::Cafe, BK::Apartment, kLavender, pinkSign},
            {-10.5f, 17.5f, 19.5f, 2, FS::TownhouseGable, BK::Shop, BK::Apartment, kWarmCream, redSign},
            {10.5f, 16, 19, 3, FS::TownhouseGable, BK::Cafe, BK::Apartment, kSkyBlue, woodSign},
            {32, 19, 19.5f, 2, FS::TownhouseGable, BK::Cafe, BK::Apartment, kIvory, blueSign},
        });
        B.rowSide(cx, cz, Side::West, {
            {-10.5f, 17, 20, 3, FS::TownhouseGable, BK::Cafe, BK::Apartment, kCoral, gold},
            {10.5f, 16, 19.5f, 2, FS::TownhouseGable, BK::Shop, BK::Apartment, kMint, woodSign},
        });
        B.rowSide(cx, cz, Side::East, {{10.5f, 17.5f, 20, 4, FS::BalconyApartment, BK::Cafe, BK::Apartment, kButter, tealSign}});
        B.gardenCourtyard(cx, cz, pinkSign, sd);
        B.streetTreesAroundBlock(cx, cz, sd);
    };

    // 模板 1（原 bi=1, bj=0）：斜阳连排商店街：北南满排骑楼窄铺
    const auto tpl1 = [&](float cx, float cz, uint32_t sd) {
        B.rowSide(cx, cz, Side::North, {
            {-32, 19, 20, 3, FS::ShopArcade, BK::Shop, BK::Apartment, kCoral, redSign},
            {-10.5f, 17, 19.5f, 4, FS::ShopArcade, BK::Cafe, BK::Apartment, kIvory, tealSign},
            {10.5f, 16.5f, 20.5f, 3, FS::TownhouseGable, BK::Shop, BK::Apartment, kMint, woodSign},
            {32, 19, 19.5f, 5, FS::BalconyApartment, BK::Shop, BK::Apartment, kButter, blueSign},
        });
        B.rowSide(cx, cz, Side::South, {
            {-32, 19, 20.5f, 4, FS::ShopArcade, BK::Cafe, BK::Apartment, kTerracotta, woodSign},
            {-10.5f, 17.5f, 20, 3, FS::ShopArcade, BK::Shop, BK::Apartment, kButter, redSign},
            {10.5f, 16.5f, 19.5f, 2, FS::TownhouseGable, BK::Cafe, BK::Apartment, kSkyBlue, blueSign},
            {32, 19, 20, 4, FS::ShopArcade, BK::Shop, BK::Apartment, kWarmCream, pinkSign},
        });
        B.rowSide(cx, cz, Side::West, {
            {-10.5f, 17, 20, 3, FS::TownhouseGable, BK::Shop, BK::Apartment, kSkyBlue, woodSign},
            {10.5f, 17, 19.5f, 5, FS::BalconyApartment, BK::Cafe, BK::Apartment, kDustyRose, pinkSign},
        });
        B.rowSide(cx, cz, Side::East, {
            {-10.5f, 16.5f, 20, 4, FS::ShopArcade, BK::Shop, BK::Apartment, kSage, tealSign},
            {10.5f, 17.5f, 19.5f, 3, FS::TownhouseGable, BK::Cafe, BK::Apartment, kSand, woodSign},
        });
        B.gardenCourtyard(cx, cz, gold, sd);
        B.streetTreesAroundBlock(cx, cz, sd);
    };

    // 模板 2（原 bi=2, bj=0）：红砖艺术工坊区：包豪斯大格窗与坡顶天窗
    const auto tpl2 = [&](float cx, float cz, uint32_t sd) {
        B.rowSide(cx, cz, Side::North, {
            {-32, 19, 20.5f, 4, FS::CourtyardLoft, BK::Cafe, BK::Office, brickDeep, gold},
            {-10.5f, 17, 20, 3, FS::CourtyardLoft, BK::Shop, BK::Office, brickDark, tealSign},
            {10.5f, 17.5f, 19.5f, 5, FS::BalconyApartment, BK::Cafe, BK::Office, kTerracotta, blueSign},
            {32, 19, 20, 4, FS::CourtyardLoft, BK::Shop, BK::Office, loftRust, redSign},
        });
        B.rowSide(cx, cz, Side::South, {
            {-32, 19, 20, 3, FS::TownhouseGable, BK::Cafe, BK::Office, brickWarm, woodSign},
            {0, 18, 20.5f, 6, FS::CourtyardLoft, BK::Shop, BK::Office, brickDeep, gold},
            {32, 19, 19.5f, 4, FS::CourtyardLoft, BK::Cafe, BK::Office, brickWarm, tealSign},
        });
        B.rowSide(cx, cz, Side::West, {{-10.5f, 16.5f, 20, 4, FS::CourtyardLoft, BK::Shop, BK::Office, brickDark, blueSign},
                                       {10.5f, 17, 19.5f, 2, FS::TownhouseGable, BK::Cafe, BK::Apartment, kWarmCream, redSign}});
        B.rowSide(cx, cz, Side::East, {{-10.5f, 17.5f, 20, 5, FS::CourtyardLoft, BK::Cafe, BK::Office, loftRust, gold},
                                       {10.5f, 16.5f, 19.5f, 3, FS::CourtyardLoft, BK::Shop, BK::Office, brickDeep, woodSign}});
        B.gardenCourtyard(cx, cz, gold, sd);
        B.streetTreesAroundBlock(cx, cz, sd);
    };

    // 模板 3（原 bi=3, bj=0）：东北转角塔楼街：角楼圆塔尖顶形成天际线
    const auto tpl3 = [&](float cx, float cz, uint32_t sd) {
        B.rowSide(cx, cz, Side::North, {
            {-32, 19, 20, 6, FS::CornerChamfer, BK::Cafe, BK::Office, kSand, tealSign},
            {-10.5f, 16.5f, 20, 4, FS::BalconyApartment, BK::Shop, BK::Apartment, kDustyRose, woodSign},
            {10.5f, 17, 19.5f, 5, FS::CornerChamfer, BK::Cafe, BK::Office, kIvory, blueSign},
            {32, 19, 20.5f, 7, FS::CornerChamfer, BK::Shop, BK::Office, kButter, redSign},
        });
        B.rowSide(cx, cz, Side::South, {
            {-32, 19, 20, 5, FS::BalconyApartment, BK::Cafe, BK::Apartment, kMint, woodSign},
            {-10.5f, 17.5f, 20.5f, 6, FS::RibbonOffice, BK::Shop, BK::Office, stoneGray, gold},
            {10.5f, 16.5f, 19.5f, 4, FS::CornerChamfer, BK::Cafe, BK::Office, kDustyRose, woodSign},
            {32, 19, 20, 5, FS::TownhouseGable, BK::Cafe, BK::Apartment, kWarmCream, tealSign},
        });
        B.rowSide(cx, cz, Side::West, {{0, 17.5f, 20, 6, FS::RibbonOffice, BK::Shop, BK::Office, glassBlue, blueSign}});
        B.rowSide(cx, cz, Side::East, {{-10.5f, 17, 20, 4, FS::BalconyApartment, BK::Cafe, BK::Apartment, kCoral, gold},
                                       {10.5f, 16.5f, 19.5f, 5, FS::BalconyApartment, BK::Shop, BK::Apartment, kIvory, redSign}});
        B.gardenCourtyard(cx, cz, pinkSign, sd);
        B.streetTreesAroundBlock(cx, cz, sd);
    };

    // 模板 4（原 bi=0, bj=1）：银杏公园：内院金黄银杏林 + 茶室亭与坡顶咖啡屋
    const auto tpl4 = [&](float cx, float cz, uint32_t sd) {
        B.parkBlock(cx, cz, sd, true, true);
        B.rowSide(cx, cz, Side::East, {{-10.5f, 17, 19.5f, 2, FS::Pavilion, BK::Cafe, BK::Cafe, kWarmCream, woodSign},
                                       {10.5f, 16, 20, 2, FS::Pavilion, BK::Cafe, BK::Cafe, kIvory, redSign}});
        B.rowSide(cx, cz, Side::South, {{-10.5f, 16.5f, 19.5f, 2, FS::TownhouseGable, BK::Cafe, BK::Cafe, kButter, woodSign},
                                        {10.5f, 17, 20, 3, FS::TownhouseGable, BK::Cafe, BK::Cafe, kSand, tealSign}});
        B.streetTreesAroundBlock(cx, cz, sd);
    };

    // 模板 5（原 bi=1, bj=1）：钟楼喷泉广场：内院广场喷泉钟楼 + 四面骑楼与阳台街墙
    const auto tpl5 = [&](float cx, float cz, uint32_t sd) {
        B.lawnQuadrants(cx, cz, sd);
        B.plan.fountains.push_back(FountainDef{cx, cz, 5.6f});
        B.plan.siteObstacles.push_back(AABB{cx - 5.8f, cz - 5.8f, cx + 5.8f, cz + 5.8f});
        const float tx = cx + 12.0f, tz = cz - 12.0f;
        B.plan.clockTowers.push_back(ClockTowerDef{tx, tz, 26.0f});
        B.plan.siteObstacles.push_back(AABB{tx - 2.8f, tz - 2.8f, tx + 2.8f, tz + 2.8f});
        // 喷泉水池外圈咖啡阳伞放在四个对角方向，避开十字小巷
        for (int k = 0; k < 4; ++k) {
            const float a = 0.7854f + static_cast<float>(k) * 1.5708f;
            B.plan.umbrellas.push_back(UmbrellaDef{cx + std::cos(a) * 15.8f, cz + std::sin(a) * 15.8f, 1.75f, 0.92f, 0.42f, 0.36f});
        }
        B.rowSide(cx, cz, Side::North, {
            {-32, 19, 20, 4, FS::ShopArcade, BK::Cafe, BK::Apartment, kWarmCream, woodSign},
            {-10.5f, 17, 20, 5, FS::BalconyApartment, BK::Shop, BK::Apartment, kIvory, tealSign},
            {10.5f, 17, 19.5f, 3, FS::ShopArcade, BK::Shop, BK::Apartment, kSand, redSign},
            {32, 19, 20.5f, 4, FS::CornerChamfer, BK::Cafe, BK::Apartment, kWarmStone, gold},
        });
        B.rowSide(cx, cz, Side::South, {
            {-32, 19, 20.5f, 4, FS::ShopArcade, BK::Shop, BK::Apartment, kBrickRed, woodSign},
        });
        B.rowSide(cx, cz, Side::West, {{-10.5f, 17, 20, 3, FS::TownhouseGable, BK::Shop, BK::Apartment, kSage, redSign},
                                       {10.5f, 16.5f, 19.5f, 4, FS::BalconyApartment, BK::Cafe, BK::Apartment, kDustyRose, pinkSign}});
        B.rowSide(cx, cz, Side::East, {{-10.5f, 17.5f, 20, 5, FS::BalconyApartment, BK::Cafe, BK::Apartment, kIvory, tealSign},
                                       {10.5f, 16.5f, 20, 4, FS::ShopArcade, BK::Shop, BK::Apartment, kMint, woodSign, true}});
        B.streetTreesAroundBlock(cx, cz, sd);
    };

    // 模板 6（原 bi=2, bj=1）：中央玻璃商务区：高层玻璃幕墙 + LED 顶环
    const auto tpl6 = [&](float cx, float cz, uint32_t sd) {
        B.rowSide(cx, cz, Side::North, {
            {-32, 19, 20.5f, 8, FS::RibbonOffice, BK::Shop, BK::Office, stoneGray, tealSign},
            {-10.5f, 17.5f, 20, 6, FS::BalconyApartment, BK::Cafe, BK::Office, kIvory, blueSign},
            {10.5f, 16.5f, 20, 8, FS::RibbonOffice, BK::Shop, BK::Office, glassBlue, gold},
            {32, 19, 20, 7, FS::CornerChamfer, BK::Cafe, BK::Office, kWarmStone, redSign},
        });
        B.rowSide(cx, cz, Side::South, {
            {-32, 19, 20, 5, FS::ShopArcade, BK::Shop, BK::Apartment, kIvory, redSign},
            {-10.5f, 17, 20.5f, 7, FS::RibbonOffice, BK::Shop, BK::Office, {0.28f, 0.35f, 0.46f}, tealSign},
            {10.5f, 17.5f, 20, 5, FS::CornerChamfer, BK::Cafe, BK::Office, kSand, blueSign},
            {32, 19, 19.5f, 6, FS::RibbonOffice, BK::Shop, BK::Office, stoneGray, gold},
        });
        B.rowSide(cx, cz, Side::West, {
            {-10.5f, 17, 20, 7, FS::CornerChamfer, BK::Cafe, BK::Office, kWarmStone, redSign},
            {10.5f, 17.5f, 20.5f, 8, FS::RibbonOffice, BK::Shop, BK::Office, {0.24f, 0.31f, 0.42f}, tealSign},
        });
        B.rowSide(cx, cz, Side::East, {
            {-10.5f, 17.5f, 20.5f, 7, FS::RibbonOffice, BK::Shop, BK::Office, glassBlue, blueSign},
            {10.5f, 16.5f, 19.5f, 6, FS::BalconyApartment, BK::Cafe, BK::Office, kMint, woodSign},
        });
        B.lawnQuadrants(cx, cz, sd);
        B.streetTreesAroundBlock(cx, cz, sd);
    };

    // 模板 7（原 bi=3, bj=1）：高层公寓天际线
    const auto tpl7 = [&](float cx, float cz, uint32_t sd) {
        B.rowSide(cx, cz, Side::North, {
            {-32, 19, 20, 7, FS::BalconyApartment, BK::Cafe, BK::Apartment, kButter, woodSign},
            {-10.5f, 16.5f, 20.5f, 6, FS::BalconyApartment, BK::Shop, BK::Apartment, kCoral, tealSign},
            {10.5f, 17.5f, 20, 8, FS::RibbonOffice, BK::Shop, BK::Office, {0.48f, 0.56f, 0.66f}, blueSign},
            {32, 19, 20, 6, FS::BalconyApartment, BK::Cafe, BK::Apartment, kMint, redSign},
        });
        B.rowSide(cx, cz, Side::South, {
            {-32, 19, 19.5f, 5, FS::BalconyApartment, BK::Cafe, BK::Apartment, kSkyBlue, woodSign},
            {0, 18, 20, 7, FS::BalconyApartment, BK::Shop, BK::Apartment, kLavender, pinkSign},
            {32, 19, 20.5f, 6, FS::BalconyApartment, BK::Cafe, BK::Apartment, kTerracotta, blueSign},
        });
        B.rowSide(cx, cz, Side::West, {{-10.5f, 17, 20, 6, FS::BalconyApartment, BK::Cafe, BK::Apartment, kIvory, tealSign},
                                       {10.5f, 17, 19.5f, 7, FS::RibbonOffice, BK::Shop, BK::Office, stoneGray, gold}});
        B.rowSide(cx, cz, Side::East, {{0, 18, 20, 5, FS::TownhouseGable, BK::Shop, BK::Apartment, kSand, woodSign}});
        B.gardenCourtyard(cx, cz, pinkSign, sd);
        B.streetTreesAroundBlock(cx, cz, sd);
    };

    // 模板 8（原 bi=0, bj=2）：老城骑楼巷
    const auto tpl8 = [&](float cx, float cz, uint32_t sd) {
        B.rowSide(cx, cz, Side::North, {
            {-32, 19, 20, 4, FS::ShopArcade, BK::Shop, BK::Apartment, kSand, redSign},
            {-10.5f, 17.5f, 20, 3, FS::ShopArcade, BK::Cafe, BK::Apartment, kTerracotta, woodSign},
            {10.5f, 16.5f, 20.5f, 5, FS::CornerChamfer, BK::Cafe, BK::Apartment, kButter, redSign},
            {32, 19, 20, 4, FS::ShopArcade, BK::Shop, BK::Apartment, kWarmCream, tealSign},
        });
        B.rowSide(cx, cz, Side::South, {
            {-32, 19, 19.5f, 4, FS::BalconyApartment, BK::Shop, BK::Apartment, kWarmCream, tealSign},
            {-10.5f, 17, 20, 3, FS::TownhouseGable, BK::Cafe, BK::Apartment, kDustyRose, woodSign},
            {10.5f, 17.5f, 20.5f, 4, FS::CourtyardLoft, BK::Shop, BK::Apartment, brickWarm, gold},
            {32, 19, 20, 3, FS::ShopArcade, BK::Shop, BK::Apartment, kCoral, woodSign},
        });
        B.rowSide(cx, cz, Side::West, {{0, 17.5f, 20, 4, FS::ShopArcade, BK::Cafe, BK::Apartment, kButter, blueSign}});
        B.rowSide(cx, cz, Side::East, {{-10.5f, 16.5f, 20, 3, FS::ShopArcade, BK::Shop, BK::Apartment, kSage, redSign},
                                       {10.5f, 17.5f, 20, 4, FS::ShopArcade, BK::Cafe, BK::Apartment, kSand, woodSign}});
        B.gardenCourtyard(cx, cz, gold, sd);
        B.streetTreesAroundBlock(cx, cz, sd);
    };

    // 模板 9（原 bi=1, bj=2）：樱花庭园：内院粉樱树阵 + 茶室亭与低层洋房（中心十字西南角）
    const auto tpl9 = [&](float cx, float cz, uint32_t sd) {
        B.parkBlock(cx, cz, sd, false, true);
        B.rowSide(cx, cz, Side::South, {{-10.5f, 17, 20, 3, FS::Pavilion, BK::Cafe, BK::Cafe, kIvory, woodSign},
                                        {10.5f, 16.5f, 19.5f, 2, FS::Pavilion, BK::Cafe, BK::Cafe, kWarmCream, redSign}});
        B.rowSide(cx, cz, Side::West, {{-10.5f, 17, 19.5f, 2, FS::TownhouseGable, BK::Cafe, BK::Cafe, kDustyRose, pinkSign},
                                       {10.5f, 17, 20, 3, FS::TownhouseGable, BK::Cafe, BK::Apartment, kButter, woodSign}});
        B.rowSide(cx, cz, Side::East, {{0, 17, 19.5f, 2, FS::Pavilion, BK::Cafe, BK::Cafe, kIvory, tealSign}});
        B.streetTreesAroundBlock(cx, cz, sd);
    };

    // 模板 10（原 bi=2, bj=2）：现代核心裙房（中心十字东南角）
    const auto tpl10 = [&](float cx, float cz, uint32_t sd) {
        B.rowSide(cx, cz, Side::North, {
            {-32, 19, 20.5f, 8, FS::RibbonOffice, BK::Shop, BK::Office, {0.28f, 0.35f, 0.46f}, tealSign},
            {-10.5f, 17.5f, 20, 6, FS::CornerChamfer, BK::Cafe, BK::Office, kWarmStone, redSign},
            {10.5f, 16.5f, 20.5f, 5, FS::ShopArcade, BK::Shop, BK::Apartment, kIvory, gold},
            {32, 19, 20, 7, FS::RibbonOffice, BK::Shop, BK::Office, glassBlue, blueSign},
        });
        B.rowSide(cx, cz, Side::South, {
            {-32, 19, 20, 6, FS::BalconyApartment, BK::Shop, BK::Apartment, kMint, tealSign},
            {-10.5f, 17, 20, 5, FS::ShopArcade, BK::Cafe, BK::Apartment, kIvory, redSign},
            {10.5f, 17.5f, 20.5f, 6, FS::BalconyApartment, BK::Shop, BK::Apartment, kTerracotta, gold},
            {32, 19, 19.5f, 4, FS::TownhouseGable, BK::Cafe, BK::Apartment, kButter, blueSign},
        });
        B.rowSide(cx, cz, Side::West, {{-10.5f, 17, 20, 7, FS::CornerChamfer, BK::Cafe, BK::Office, kWarmStone, redSign},
                                       {10.5f, 17, 20, 8, FS::RibbonOffice, BK::Shop, BK::Office, stoneGray, gold}});
        B.rowSide(cx, cz, Side::East, {{-10.5f, 17.5f, 20, 6, FS::RibbonOffice, BK::Cafe, BK::Office, glassBlue, blueSign},
                                       {10.5f, 16.5f, 19.5f, 5, FS::BalconyApartment, BK::Shop, BK::Apartment, kLavender, pinkSign}});
        B.lawnQuadrants(cx, cz, sd);
        B.streetTreesAroundBlock(cx, cz, sd);
    };

    // 模板 11（原 bi=3, bj=2）：糖果色公寓街
    const auto tpl11 = [&](float cx, float cz, uint32_t sd) {
        B.rowSide(cx, cz, Side::North, {
            {-32, 19, 20, 5, FS::BalconyApartment, BK::Cafe, BK::Apartment, kCoral, woodSign},
            {-10.5f, 17, 20.5f, 4, FS::BalconyApartment, BK::Shop, BK::Apartment, kMint, redSign},
            {10.5f, 17.5f, 20, 5, FS::TownhouseGable, BK::Cafe, BK::Apartment, kButter, blueSign},
            {32, 19, 20, 4, FS::TownhouseGable, BK::Shop, BK::Apartment, kSkyBlue, woodSign},
        });
        B.rowSide(cx, cz, Side::South, {
            {-32, 19, 20.5f, 6, FS::BalconyApartment, BK::Cafe, BK::Apartment, kButter, blueSign},
            {-10.5f, 16.5f, 20, 4, FS::TownhouseGable, BK::Cafe, BK::Apartment, kLavender, pinkSign},
            {10.5f, 17, 19.5f, 3, FS::TownhouseGable, BK::Shop, BK::Apartment, kIvory, redSign},
            {32, 19, 20, 5, FS::BalconyApartment, BK::Shop, BK::Apartment, kCoral, tealSign},
        });
        B.rowSide(cx, cz, Side::West, {{-10.5f, 17, 20, 4, FS::TownhouseGable, BK::Cafe, BK::Apartment, kMint, woodSign},
                                       {10.5f, 17.5f, 20, 5, FS::BalconyApartment, BK::Shop, BK::Apartment, kLavender, pinkSign}});
        B.rowSide(cx, cz, Side::East, {{-10.5f, 16.5f, 20, 4, FS::BalconyApartment, BK::Cafe, BK::Apartment, kSkyBlue, blueSign},
                                       {10.5f, 17.5f, 20, 5, FS::BalconyApartment, BK::Shop, BK::Apartment, kButter, redSign}});
        B.gardenCourtyard(cx, cz, pinkSign, sd);
        B.streetTreesAroundBlock(cx, cz, sd);
    };

    // 模板 12（原 bi=0, bj=3）：西南花园住宅
    const auto tpl12 = [&](float cx, float cz, uint32_t sd) {
        B.rowSide(cx, cz, Side::North, {
            {-32, 19, 20, 3, FS::TownhouseGable, BK::Cafe, BK::Apartment, kIvory, redSign},
            {-10.5f, 17, 20, 4, FS::BalconyApartment, BK::Cafe, BK::Apartment, kSage, woodSign},
            {10.5f, 16.5f, 19.5f, 2, FS::TownhouseGable, BK::Shop, BK::Apartment, kButter, blueSign},
            {32, 19, 20, 3, FS::TownhouseGable, BK::Cafe, BK::Apartment, kSand, tealSign},
        });
        B.rowSide(cx, cz, Side::South, {{-10.5f, 17.5f, 20, 3, FS::TownhouseGable, BK::Cafe, BK::Apartment, kWarmCream, woodSign},
                                        {10.5f, 17, 20.5f, 4, FS::CornerChamfer, BK::Cafe, BK::Apartment, kDustyRose, woodSign}});
        B.rowSide(cx, cz, Side::East, {{-10.5f, 17, 20, 2, FS::TownhouseGable, BK::Cafe, BK::Apartment, kMint, redSign},
                                       {10.5f, 17, 20, 4, FS::BalconyApartment, BK::Shop, BK::Apartment, kIvory, blueSign}});
        B.gardenCourtyard(cx, cz, pinkSign, sd);
        B.streetTreesAroundBlock(cx, cz, sd);
    };

    // 模板 13（原 bi=1, bj=3）：旧仓库咖啡与灯串院子
    const auto tpl13 = [&](float cx, float cz, uint32_t sd) {
        B.rowSide(cx, cz, Side::North, {
            {-32, 19, 20, 4, FS::CourtyardLoft, BK::Cafe, BK::Office, {0.68f, 0.32f, 0.26f}, gold},
            {-10.5f, 17, 20, 3, FS::CourtyardLoft, BK::Cafe, BK::Apartment, {0.76f, 0.42f, 0.30f}, redSign},
            {10.5f, 17, 20.5f, 5, FS::BalconyApartment, BK::Cafe, BK::Apartment, kMint, tealSign},
            {32, 19, 19.5f, 4, FS::CourtyardLoft, BK::Shop, BK::Office, brickWarm, gold},
        });
        B.rowSide(cx, cz, Side::South, {
            {-32, 19, 20.5f, 4, FS::CourtyardLoft, BK::Shop, BK::Apartment, brickDeep, woodSign},
            {0, 18, 20, 2, FS::Pavilion, BK::Cafe, BK::Cafe, kWarmCream, woodSign},
            {32, 19, 20, 3, FS::TownhouseGable, BK::Cafe, BK::Apartment, kTerracotta, blueSign},
        });
        B.rowSide(cx, cz, Side::East, {{10.5f, 17, 20, 4, FS::BalconyApartment, BK::Cafe, BK::Apartment, kButter, tealSign}});
        B.lawnQuadrants(cx, cz, sd);
        // 院子里加一盏小喷泉与咖啡伞
        B.plan.fountains.push_back(FountainDef{cx, cz, 2.4f});
        B.plan.siteObstacles.push_back(AABB{cx - 2.6f, cz - 2.6f, cx + 2.6f, cz + 2.6f});
        for (int k = 0; k < 4; ++k) {
            const float a = 0.7854f + static_cast<float>(k) * 1.5708f;
            B.plan.umbrellas.push_back(UmbrellaDef{cx + std::cos(a) * 18.4f, cz + std::sin(a) * 18.4f, 1.5f, 0.88f, 0.30f, 0.26f});
        }
        B.streetTreesAroundBlock(cx, cz, sd);
    };

    // 模板 14（原 bi=2, bj=3）：南郊彩色联排别墅带（压出天际线层次）
    const auto tpl14 = [&](float cx, float cz, uint32_t sd) {
        B.rowSide(cx, cz, Side::North, {
            {-32, 19, 20, 2, FS::TownhouseGable, BK::Cafe, BK::Apartment, kIvory, redSign},
            {-10.5f, 17.5f, 20.5f, 2, FS::TownhouseGable, BK::Cafe, BK::Apartment, kCoral, woodSign},
            {10.5f, 17, 20, 3, FS::TownhouseGable, BK::Cafe, BK::Apartment, kMint, blueSign},
            {32, 19, 20, 2, FS::TownhouseGable, BK::Cafe, BK::Apartment, kWarmCream, tealSign},
        });
        B.rowSide(cx, cz, Side::South, {
            {-32, 19, 20, 2, FS::TownhouseGable, BK::Cafe, BK::Apartment, kButter, woodSign},
            {-10.5f, 17, 20, 3, FS::TownhouseGable, BK::Cafe, BK::Apartment, kLavender, pinkSign},
            {10.5f, 17.5f, 20, 2, FS::TownhouseGable, BK::Shop, BK::Apartment, kSkyBlue, blueSign},
            {32, 19, 20.5f, 3, FS::TownhouseGable, BK::Cafe, BK::Apartment, kSage, tealSign},
        });
        B.rowSide(cx, cz, Side::West, {{-10.5f, 16.5f, 20, 2, FS::TownhouseGable, BK::Cafe, BK::Apartment, kWarmCream, tealSign},
                                       {10.5f, 17.5f, 20, 3, FS::TownhouseGable, BK::Shop, BK::Apartment, kSage, redSign}});
        B.rowSide(cx, cz, Side::East, {{-10.5f, 17, 20, 3, FS::TownhouseGable, BK::Cafe, BK::Apartment, kButter, woodSign},
                                       {10.5f, 17.5f, 20, 2, FS::TownhouseGable, BK::Cafe, BK::Apartment, kDustyRose, pinkSign}});
        B.gardenCourtyard(cx, cz, pinkSign, sd);
        B.streetTreesAroundBlock(cx, cz, sd);
    };

    // 模板 15（原 bi=3, bj=3）：东南屋顶花园综合体
    const auto tpl15 = [&](float cx, float cz, uint32_t sd) {
        B.rowSide(cx, cz, Side::North, {
            {-32, 19, 20, 7, FS::RibbonOffice, BK::Shop, BK::Office, {0.40f, 0.48f, 0.60f}, tealSign},
            {-10.5f, 17.5f, 20.5f, 5, FS::BalconyApartment, BK::Cafe, BK::Apartment, kWarmCream, woodSign},
            {10.5f, 17, 20, 6, FS::BalconyApartment, BK::Shop, BK::Apartment, kTerracotta, gold},
            {32, 19, 20, 6, FS::CornerChamfer, BK::Shop, BK::Office, kSand, redSign},
        });
        B.rowSide(cx, cz, Side::South, {
            {-32, 19, 20, 5, FS::CornerChamfer, BK::Cafe, BK::Office, kIvory, blueSign},
            {0, 18, 20, 6, FS::RibbonOffice, BK::Shop, BK::Office, glassBlue, tealSign},
            {32, 19, 20, 5, FS::BalconyApartment, BK::Cafe, BK::Apartment, kMint, woodSign},
        });
        B.rowSide(cx, cz, Side::West, {{-10.5f, 17, 20, 5, FS::BalconyApartment, BK::Shop, BK::Apartment, kCoral, gold},
                                       {10.5f, 17.5f, 20, 4, FS::TownhouseGable, BK::Cafe, BK::Apartment, kIvory, woodSign}});
        B.rowSide(cx, cz, Side::East, {{0, 17.5f, 20, 6, FS::CornerChamfer, BK::Shop, BK::Office, kSand, redSign}});
        B.lawnQuadrants(cx, cz, sd);
        B.streetTreesAroundBlock(cx, cz, sd);
    };

    // ---- 街区落位：中心 4×4 永远按原版手工布局摆放（薄荷楼/出生点/任务锚点都在其中），
    // 外围街区按 (bj*N+bi)%16 循环套用上面 16 个手工模板，种子按街区序号递推（纯确定性）。
    constexpr int kGridN = citycfg::TOWN_GRID_BLOCKS;
    constexpr int kCenterOff = kGridN / 2 - 2; // 中心主题区起点：4×4 -> 0，24×24 -> 10
    const std::function<void(float, float, uint32_t)> tpls[16] = {
        tpl0, tpl1, tpl2, tpl3, tpl4, tpl5, tpl6, tpl7,
        tpl8, tpl9, tpl10, tpl11, tpl12, tpl13, tpl14, tpl15};
    static const uint32_t kTplSeed[16] = {15, 16, 17, 18, 41, 11, 21, 13, 19, 51, 22, 24, 25, 26, 27, 28};
    float centers[kGridN];
    for (int i = 0; i < kGridN; ++i)
        centers[i] = (static_cast<float>(i) - static_cast<float>(kGridN / 2) + 0.5f) * 112.0f;

    // 每栋楼在原生成器里消耗两个 nextSeed。预计算街区前缀后，单独生成任意街区也能得到相同 seed/UID。
    constexpr int kLotCounts[16] = {11, 12, 11, 11, 4, 9, 12, 10, 11, 5, 12, 12, 8, 8, 12, 10};
    static const std::vector<uint32_t> seedStarts = [&] {
        std::vector<uint32_t> out(static_cast<size_t>(kGridN * kGridN));
        uint32_t next = 100;
        for (int bj = 0; bj < kGridN; ++bj) {
            for (int bi = 0; bi < kGridN; ++bi) {
                const int idx = bj * kGridN + bi;
                out[static_cast<size_t>(idx)] = next;
                const bool core = bi >= kGridN / 2 - 2 && bi < kGridN / 2 + 2 &&
                                  bj >= kGridN / 2 - 2 && bj < kGridN / 2 + 2;
                const int t = core ? (bj - (kGridN / 2 - 2)) * 4 + (bi - (kGridN / 2 - 2)) : idx % 16;
                next += static_cast<uint32_t>(2 * kLotCounts[t]);
            }
        }
        return out;
    }();
    const int biBegin = onlySx >= 0 ? std::max(0, onlySx - 1) : 0;
    const int biEnd = onlySx >= 0 ? std::min(kGridN - 1, onlySx) : kGridN - 1;
    const int bjBegin = onlySz >= 0 ? std::max(0, onlySz - 1) : 0;
    const int bjEnd = onlySz >= 0 ? std::min(kGridN - 1, onlySz) : kGridN - 1;
    if (!skeletonOnly) {
        for (int bj = bjBegin; bj <= bjEnd; ++bj) {
            for (int bi = biBegin; bi <= biEnd; ++bi) {
                const int idx = bj * kGridN + bi;
                B.nextSeed = seedStarts[static_cast<size_t>(idx)];
                const float cx = centers[bi], cz = centers[bj];
                if (bi >= kCenterOff && bi < kCenterOff + 4 && bj >= kCenterOff && bj < kCenterOff + 4) {
                    const int t = (bj - kCenterOff) * 4 + (bi - kCenterOff);
                    tpls[t](cx, cz, kTplSeed[t]);
                } else {
                    const int t = idx % 16;
                    tpls[t](cx, cz, 300u + static_cast<uint32_t>(idx));
                }
            }
        }
    }

    const float townHalf = static_cast<float>(citycfg::TOWN_GRID_BLOCKS / 2) * 112.0f;
    std::vector<float> roadCenters;
    for (int k = citycfg::ROAD_GRID_MIN; k <= citycfg::ROAD_GRID_MAX; ++k)
        roadCenters.push_back(static_cast<float>(k) * 112.0f);
    auto nearRoad = [](float t, float threshold) {
        const float nearest = std::round(t / 112.0f) * 112.0f;
        return std::fabs(t - nearest) < threshold;
    };
    auto keepPoint = [&](float x, float z) {
        if (onlySx < 0) return true;
        const float minX = onlySx == 0 ? -(townHalf + 9.0f) : centers[onlySx - 1];
        const float maxX = onlySx == citycfg::TOWN_GRID_BLOCKS ? townHalf + 9.0f : centers[onlySx];
        const float minZ = onlySz == 0 ? -(townHalf + 9.0f) : centers[onlySz - 1];
        const float maxZ = onlySz == citycfg::TOWN_GRID_BLOCKS ? townHalf + 9.0f : centers[onlySz];
        return (onlySx == 0 || x > minX) && (onlySx == citycfg::TOWN_GRID_BLOCKS || x <= maxX) &&
               (onlySz == 0 || z > minZ) && (onlySz == citycfg::TOWN_GRID_BLOCKS || z <= maxZ);
    };

    if (!skeletonOnly) {
        // 街道主灯杆。单分桶生成时只保留本分桶点位，全局采样公式不变。
        for (float rc : roadCenters) {
            if (onlySx >= 0) {
                const float minX = onlySx == 0 ? -(townHalf + 9.0f) : centers[onlySx - 1];
                const float maxX = onlySx == citycfg::TOWN_GRID_BLOCKS ? townHalf + 9.0f : centers[onlySx];
                const float minZ = onlySz == 0 ? -(townHalf + 9.0f) : centers[onlySz - 1];
                const float maxZ = onlySz == citycfg::TOWN_GRID_BLOCKS ? townHalf + 9.0f : centers[onlySz];
                if ((rc < minX - 10.3f || rc > maxX + 10.3f) && (rc < minZ - 10.3f || rc > maxZ + 10.3f)) continue;
            }
            for (float t = -townHalf + 18.0f; t <= townHalf - 18.0f; t += 36.0f) {
                if (nearRoad(t, 15.0f)) continue;
                const float pts[4][2] = {{rc - 10.3f, t}, {rc + 10.3f, t}, {t, rc - 10.3f}, {t, rc + 10.3f}};
                for (const auto& pt : pts) if (keepPoint(pt[0], pt[1])) B.plan.lamps.push_back({pt[0], pt[1], 1.0f});
            }
        }

        // propIdx 按全局道路序号与采样序号恢复，避免懒生成改变道具种类分布。
        int propTCount = 0;
        for (float t = -townHalf + 28.0f; t <= townHalf - 28.0f; t += 28.0f) if (!nearRoad(t, 14.0f)) ++propTCount;
        for (size_t ri = 0; ri < roadCenters.size(); ++ri) {
            const float rc = roadCenters[ri];
            int ti = 0;
            for (float t = -townHalf + 28.0f; t <= townHalf - 28.0f; t += 28.0f) {
                if (nearRoad(t, 14.0f)) continue;
                const uint32_t propIdx = static_cast<uint32_t>(ri * static_cast<size_t>(propTCount) + ti);
                ++ti;
                if ((propIdx % 3) == 0) {
                    const float x = rc + 10.5f, z = t;
                    if (keepPoint(x, z)) B.plan.props.push_back(PropSpawn{x, z, 0.85f, 0.85f, 0.85f, 0.74f, 0.55f, 0.32f});
                } else if ((propIdx % 3) == 1) {
                    const float x = t, z = rc - 10.5f;
                    if (keepPoint(x, z)) B.plan.props.push_back(PropSpawn{x, z, 0.72f, 1.1f, 0.72f, 0.22f, 0.40f, 0.32f});
                }
            }
        }
    }

    // 快递道路点是轻量纯坐标，骨架阶段一次建立；街区生成不再重复携带。
    if (onlySx < 0) {
        for (float rx : roadCenters) {
            for (float t = -townHalf + 16.0f; t <= townHalf - 16.0f; t += 16.0f) {
                if (nearRoad(t, 16.0f)) continue;
                const float laneOff = (rx >= roadCenters.back()) ? -4.5f : 4.5f;
                B.plan.roadWaypoints.push_back(Vec2{rx + laneOff, t});
                B.plan.roadWaypoints.push_back(Vec2{t, rx + laneOff});
            }
        }
    }

    // (N+1)^2 个空间分桶；单分桶模式只创建目标桶，桶外生成内容直接丢弃。
    const int sectorN = citycfg::TOWN_GRID_BLOCKS + 1;
    std::vector<float> bounds(static_cast<size_t>(sectorN) + 1u);
    bounds[0] = -(townHalf + 9.0f);
    for (int i = 1; i < sectorN; ++i) bounds[static_cast<size_t>(i)] = centers[static_cast<size_t>(i - 1)];
    bounds[static_cast<size_t>(sectorN)] = townHalf + 9.0f;
    if (onlySx >= 0) {
        B.plan.sectors.resize(1);
        TownSector& sec = B.plan.sectors[0];
        sec.sx = onlySx; sec.sz = onlySz;
        sec.minX = bounds[onlySx]; sec.maxX = bounds[onlySx + 1];
        sec.minZ = bounds[onlySz]; sec.maxZ = bounds[onlySz + 1];
    } else {
        B.plan.sectors.resize(static_cast<size_t>(sectorN) * static_cast<size_t>(sectorN));
        for (int sx = 0; sx < sectorN; ++sx) {
            for (int sz = 0; sz < sectorN; ++sz) {
                TownSector& sec = B.plan.sectors[static_cast<size_t>(sx) * sectorN + sz];
                sec.sx = sx; sec.sz = sz; sec.generated = !skeletonOnly;
                sec.minX = bounds[sx]; sec.maxX = bounds[sx + 1];
                sec.minZ = bounds[sz]; sec.maxZ = bounds[sz + 1];
            }
        }
    }
    auto bucketOf = [&](float x, float z) -> size_t {
        int sx = 0, sz = 0;
        while (sx < citycfg::TOWN_GRID_BLOCKS && x > bounds[static_cast<size_t>(sx + 1)]) ++sx;
        while (sz < citycfg::TOWN_GRID_BLOCKS && z > bounds[static_cast<size_t>(sz + 1)]) ++sz;
        if (onlySx >= 0) return (sx == onlySx && sz == onlySz) ? 0u : static_cast<size_t>(-1);
        return static_cast<size_t>(sx) * sectorN + sz;
    };
    for (const auto& b : B.plan.buildings) {
        const size_t i = bucketOf((b.footprint.minX + b.footprint.maxX) * 0.5f,
                                  (b.footprint.minZ + b.footprint.maxZ) * 0.5f);
        if (i != static_cast<size_t>(-1)) B.plan.sectors[i].buildings.push_back(b);
    }

    auto inMintForecourt = [](float x, float z) {
        return x > -15.5f && x < -0.5f && std::fabs(z - (-38.65f)) < 4.8f;
    };
    B.plan.trees.erase(std::remove_if(B.plan.trees.begin(), B.plan.trees.end(),
                                      [&](const TreeDef& t) { return inMintForecourt(t.x, t.z); }), B.plan.trees.end());
    B.plan.props.erase(std::remove_if(B.plan.props.begin(), B.plan.props.end(),
                                      [&](const PropSpawn& p) { return inMintForecourt(p.x, p.z); }), B.plan.props.end());
    for (const auto& p : B.plan.props) {
        const size_t i = bucketOf(p.x, p.z);
        if (i != static_cast<size_t>(-1)) B.plan.sectors[i].props.push_back(p);
    }
    for (const auto& t : B.plan.trees) {
        const size_t i = bucketOf(t.x, t.z);
        if (i != static_cast<size_t>(-1)) B.plan.sectors[i].trees.push_back(t);
    }
    for (const auto& l : B.plan.lamps) {
        const size_t i = bucketOf(l.x, l.z);
        if (i != static_cast<size_t>(-1)) B.plan.sectors[i].lamps.push_back(l);
    }
    for (const auto& cb : B.plan.decorBoxes) {
        const size_t i = bucketOf((cb.box.minX + cb.box.maxX) * 0.5f, (cb.box.minZ + cb.box.maxZ) * 0.5f);
        if (i != static_cast<size_t>(-1)) B.plan.sectors[i].decorBoxes.push_back(cb);
    }
    for (const auto& cb : B.plan.glowBoxes) {
        const size_t i = bucketOf((cb.box.minX + cb.box.maxX) * 0.5f, (cb.box.minZ + cb.box.maxZ) * 0.5f);
        if (i != static_cast<size_t>(-1)) B.plan.sectors[i].glowBoxes.push_back(cb);
    }
    for (const auto& f : B.plan.fountains) {
        const size_t i = bucketOf(f.x, f.z);
        if (i != static_cast<size_t>(-1)) B.plan.sectors[i].fountains.push_back(f);
    }
    for (const auto& ct : B.plan.clockTowers) {
        const size_t i = bucketOf(ct.x, ct.z);
        if (i != static_cast<size_t>(-1)) B.plan.sectors[i].clockTowers.push_back(ct);
    }
    for (const auto& um : B.plan.umbrellas) {
        const size_t i = bucketOf(um.x, um.z);
        if (i != static_cast<size_t>(-1)) B.plan.sectors[i].umbrellas.push_back(um);
    }
    for (const auto& a : B.plan.siteObstacles) {
        const size_t i = bucketOf((a.minX + a.maxX) * 0.5f, (a.minZ + a.maxZ) * 0.5f);
        if (i != static_cast<size_t>(-1)) B.plan.sectors[i].siteObstacles.push_back(a);
    }

    return B.plan;
}

} // namespace

CuratedTownPlan generateCuratedTown(bool shellOnly) {
    return generateTown(shellOnly, -1, -1, false);
}

CuratedTownPlan generateCuratedTownStreaming() {
    return generateTown(true, -1, -1, true);
}

CuratedTownPlan generateCuratedTownSector(int sx, int sz, bool shellOnly) {
    return generateTown(shellOnly, sx, sz, false);
}

const char* curatedDistrictName(float x, float z) {
    constexpr int kN = citycfg::TOWN_GRID_BLOCKS;
    constexpr int kHalf = kN / 2;
    // 行按 z 从北到南、列按 x 从西到东，取最近街区中心
    int bi = 0, bj = 0;
    float bestX = 1e9f, bestZ = 1e9f;
    for (int i = 0; i < kN; ++i) {
        const float c = (static_cast<float>(i) - static_cast<float>(kHalf) + 0.5f) * 112.0f;
        if (std::fabs(x - c) < bestX) { bestX = std::fabs(x - c); bi = i; }
        if (std::fabs(z - c) < bestZ) { bestZ = std::fabs(z - c); bj = i; }
    }
    if constexpr (kN == 4) {
        static const char* names[4][4] = {
            {"北坡洋房区", "斜阳商店街", "红砖工坊区", "转角塔楼街"},
            {"银杏公园", "钟楼喷泉广场", "中央玻璃商务区", "高层公寓街"},
            {"老城骑楼巷", "樱花庭园", "现代办公区", "糖果色住宅街"},
            {"西南花园住宅", "旧仓库咖啡院", "南郊联排别墅", "东南屋顶花园"}
        };
        return names[bj][bi];
    } else {
        // 大规模：外围街区按模板循环落位，片区名按方位+序号模板化生成（北 1 排在最北）
        static thread_local char buf[64];
        const char* ns = bj < kHalf ? "北" : "南";
        const int nn = bj < kHalf ? (kHalf - bj) : (bj - kHalf + 1);
        const char* ew = bi < kHalf ? "西" : "东";
        const int en = bi < kHalf ? (kHalf - bi) : (bi - kHalf + 1);
        const bool themed = bi >= kHalf - 2 && bi < kHalf + 2 && bj >= kHalf - 2 && bj < kHalf + 2;
        if (themed) {
            static const char* core[4][4] = {
                {"北坡洋房区", "斜阳商店街", "红砖工坊区", "转角塔楼街"},
                {"银杏公园", "钟楼喷泉广场", "中央玻璃商务区", "高层公寓街"},
                {"老城骑楼巷", "樱花庭园", "现代办公区", "糖果色住宅街"},
                {"西南花园住宅", "旧仓库咖啡院", "南郊联排别墅", "东南屋顶花园"}
            };
            return core[bj - (kHalf - 2)][bi - (kHalf - 2)];
        }
        std::snprintf(buf, sizeof(buf), "%s%d排·%s%d列", ns, nn, ew, en);
        return buf;
    }
}

} // namespace city
