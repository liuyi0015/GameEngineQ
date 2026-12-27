#include "TownPlan.h"

#include <algorithm>

#include <cmath>
#include <initializer_list>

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

CuratedTownPlan generateCuratedTown() {
    Builder B{};

    // 街区中心坐标：bi, bj ∈ {0,1,2,3} -> {-168, -56, 56, 168}，马路在 {-224,-112,0,112,224}
    const float centers[4] = {-168.0f, -56.0f, 56.0f, 168.0f};
    const Palette gold{1.0f, 0.78f, 0.30f}, redSign{0.88f, 0.26f, 0.22f}, tealSign{0.16f, 0.62f, 0.64f},
                 woodSign{0.48f, 0.26f, 0.18f}, blueSign{0.22f, 0.44f, 0.78f}, pinkSign{0.88f, 0.42f, 0.56f};

    using Side = SlotSide;
    using FS = FacadeStyle;
    using BK = BuildingKind;
    constexpr Palette stoneGray{0.34f, 0.42f, 0.52f}, glassBlue{0.50f, 0.58f, 0.70f}, brickDeep{0.68f, 0.33f, 0.26f};
    constexpr Palette brickWarm{0.80f, 0.44f, 0.30f}, brickDark{0.58f, 0.30f, 0.26f}, loftRust{0.72f, 0.40f, 0.32f};

    // 街区行（bj）× 列（bi）对应 centers = {-168, -56, 56, 168}；rowSide 只写本侧槽位，东/西侧不重复放 ±32 角位

    // ---- (bi=0, bj=0) (-168,-168) 北坡洋房别墅区：坡顶洋房与阳台公寓混排 ----
    {
        const float cx = -168.0f, cz = -168.0f;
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
        B.gardenCourtyard(cx, cz, pinkSign, 15);
        B.streetTreesAroundBlock(cx, cz, 15);
    }

    // ---- (bi=1, bj=0) (-56,-168) 斜阳连排商店街：北南满排骑楼窄铺 ----
    {
        const float cx = -56.0f, cz = -168.0f;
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
        B.gardenCourtyard(cx, cz, gold, 16);
        B.streetTreesAroundBlock(cx, cz, 16);
    }

    // ---- (bi=2, bj=0) (56,-168) 红砖艺术工坊区：包豪斯大格窗与坡顶天窗 ----
    {
        const float cx = 56.0f, cz = -168.0f;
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
        B.gardenCourtyard(cx, cz, gold, 17);
        B.streetTreesAroundBlock(cx, cz, 17);
    }

    // ---- (bi=3, bj=0) (168,-168) 东北转角塔楼街：角楼圆塔尖顶形成天际线 ----
    {
        const float cx = 168.0f, cz = -168.0f;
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
        B.gardenCourtyard(cx, cz, pinkSign, 18);
        B.streetTreesAroundBlock(cx, cz, 18);
    }

    // ---- (bi=0, bj=1) (-168,-56) 银杏公园：内院金黄银杏林 + 茶室亭与坡顶咖啡屋 ----
    {
        const float cx = -168.0f, cz = -56.0f;
        B.parkBlock(cx, cz, 41, true, true);
        B.rowSide(cx, cz, Side::East, {{-10.5f, 17, 19.5f, 2, FS::Pavilion, BK::Cafe, BK::Cafe, kWarmCream, woodSign},
                                       {10.5f, 16, 20, 2, FS::Pavilion, BK::Cafe, BK::Cafe, kIvory, redSign}});
        B.rowSide(cx, cz, Side::South, {{-10.5f, 16.5f, 19.5f, 2, FS::TownhouseGable, BK::Cafe, BK::Cafe, kButter, woodSign},
                                        {10.5f, 17, 20, 3, FS::TownhouseGable, BK::Cafe, BK::Cafe, kSand, tealSign}});
        B.streetTreesAroundBlock(cx, cz, 41);
    }

    // ---- (bi=1, bj=1) (-56,-56) 钟楼喷泉广场：内院广场喷泉钟楼 + 四面骑楼与阳台街墙 ----
    {
        const float cx = -56.0f, cz = -56.0f;
        B.lawnQuadrants(cx, cz, 11);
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
        B.streetTreesAroundBlock(cx, cz, 11);
    }

    // ---- (bi=2, bj=1) (56,-56) 中央玻璃商务区：高层玻璃幕墙 + LED 顶环 ----
    {
        const float cx = 56.0f, cz = -56.0f;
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
        B.lawnQuadrants(cx, cz, 21);
        B.streetTreesAroundBlock(cx, cz, 21);
    }

    // ---- (bi=3, bj=1) (168,-56) 高层公寓天际线 ----
    {
        const float cx = 168.0f, cz = -56.0f;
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
        B.gardenCourtyard(cx, cz, pinkSign, 13);
        B.streetTreesAroundBlock(cx, cz, 13);
    }

    // ---- (bi=0, bj=2) (-168,56) 老城骑楼巷 ----
    {
        const float cx = -168.0f, cz = 56.0f;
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
        B.gardenCourtyard(cx, cz, gold, 19);
        B.streetTreesAroundBlock(cx, cz, 19);
    }

    // ---- (bi=1, bj=2) (-56,56) 樱花庭园：内院粉樱树阵 + 茶室亭与低层洋房（中心十字西南角） ----
    {
        const float cx = -56.0f, cz = 56.0f;
        B.parkBlock(cx, cz, 51, false, true);
        B.rowSide(cx, cz, Side::South, {{-10.5f, 17, 20, 3, FS::Pavilion, BK::Cafe, BK::Cafe, kIvory, woodSign},
                                        {10.5f, 16.5f, 19.5f, 2, FS::Pavilion, BK::Cafe, BK::Cafe, kWarmCream, redSign}});
        B.rowSide(cx, cz, Side::West, {{-10.5f, 17, 19.5f, 2, FS::TownhouseGable, BK::Cafe, BK::Cafe, kDustyRose, pinkSign},
                                       {10.5f, 17, 20, 3, FS::TownhouseGable, BK::Cafe, BK::Apartment, kButter, woodSign}});
        B.rowSide(cx, cz, Side::East, {{0, 17, 19.5f, 2, FS::Pavilion, BK::Cafe, BK::Cafe, kIvory, tealSign}});
        B.streetTreesAroundBlock(cx, cz, 51);
    }

    // ---- (bi=2, bj=2) (56,56) 现代核心裙房（中心十字东南角） ----
    {
        const float cx = 56.0f, cz = 56.0f;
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
        B.lawnQuadrants(cx, cz, 22);
        B.streetTreesAroundBlock(cx, cz, 22);
    }

    // ---- (bi=3, bj=2) (168,56) 糖果色公寓街 ----
    {
        const float cx = 168.0f, cz = 56.0f;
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
        B.gardenCourtyard(cx, cz, pinkSign, 24);
        B.streetTreesAroundBlock(cx, cz, 24);
    }

    // ---- (bi=0, bj=3) (-168,168) 西南花园住宅 ----
    {
        const float cx = -168.0f, cz = 168.0f;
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
        B.gardenCourtyard(cx, cz, pinkSign, 25);
        B.streetTreesAroundBlock(cx, cz, 25);
    }

    // ---- (bi=1, bj=3) (-56,168) 旧仓库咖啡与灯串院子 ----
    {
        const float cx = -56.0f, cz = 168.0f;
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
        B.lawnQuadrants(cx, cz, 26);
        // 院子里加一盏小喷泉与咖啡伞
        B.plan.fountains.push_back(FountainDef{cx, cz, 2.4f});
        B.plan.siteObstacles.push_back(AABB{cx - 2.6f, cz - 2.6f, cx + 2.6f, cz + 2.6f});
        for (int k = 0; k < 4; ++k) {
            const float a = 0.7854f + static_cast<float>(k) * 1.5708f;
            B.plan.umbrellas.push_back(UmbrellaDef{cx + std::cos(a) * 18.4f, cz + std::sin(a) * 18.4f, 1.5f, 0.88f, 0.30f, 0.26f});
        }
        B.streetTreesAroundBlock(cx, cz, 26);
    }

    // ---- (bi=2, bj=3) (56,168) 南郊彩色联排别墅带（压出天际线层次） ----
    {
        const float cx = 56.0f, cz = 168.0f;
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
        B.gardenCourtyard(cx, cz, pinkSign, 27);
        B.streetTreesAroundBlock(cx, cz, 27);
    }

    // ---- (bi=3, bj=3) (168,168) 东南屋顶花园综合体 ----
    {
        const float cx = 168.0f, cz = 168.0f;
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
        B.lawnQuadrants(cx, cz, 28);
        B.streetTreesAroundBlock(cx, cz, 28);
    }

    // 街道主灯杆：沿五条 N-S 与五条 E-W 马路两侧路缘（距路中心 ±10.3m），每 40m 一盏（避开路口 15m 范围）
    const float roadCenters[5] = {-224.0f, -112.0f, 0.0f, 112.0f, 224.0f};
    for (float rc : roadCenters) {
        for (float t = -206.0f; t <= 206.0f; t += 36.0f) {
            bool nearCross = false;
            for (float other : roadCenters) if (std::fabs(t - other) < 15.0f) nearCross = true;
            if (nearCross) continue;
            B.plan.lamps.push_back({rc - 10.3f, t, 1.0f});
            B.plan.lamps.push_back({rc + 10.3f, t, 1.0f});
            B.plan.lamps.push_back({t, rc - 10.3f, 1.0f});
            B.plan.lamps.push_back({t, rc + 10.3f, 1.0f});
        }
    }

    // 人行道可撞飞纸箱/垃圾桶：放在路缘旁但避开马路中心与建筑正门（东/西/南/北人行道内沿 ±10.4m）
    uint32_t propIdx = 0;
    for (float rc : roadCenters) {
        for (float t = -196.0f; t <= 196.0f; t += 28.0f) {
            bool nearCross = false;
            for (float other : roadCenters) if (std::fabs(t - other) < 14.0f) nearCross = true;
            if (nearCross) continue;
            if ((propIdx % 3) == 0) {
                PropSpawn p{rc + 10.5f, t, 0.85f, 0.85f, 0.85f, 0.74f, 0.55f, 0.32f};
                B.plan.props.push_back(p);
            } else if ((propIdx % 3) == 1) {
                PropSpawn p{t, rc - 10.5f, 0.72f, 1.1f, 0.72f, 0.22f, 0.40f, 0.32f};
                B.plan.props.push_back(p);
            }
            ++propIdx;
        }
    }

    // 固定快递道路点：所有 5×5 交叉路网内非路口中心的右行车道点（保证任务目标永远在城内的马路上）
    for (float rx : roadCenters) {
        for (float t = -208.0f; t <= 208.0f; t += 16.0f) {
            bool nearCross = false;
            for (float other : roadCenters) if (std::fabs(t - other) < 16.0f) nearCross = true;
            if (nearCross) continue;
            const float laneOff = (rx >= 224.0f) ? -4.5f : ((rx <= -224.0f) ? 4.5f : 4.5f);
            B.plan.roadWaypoints.push_back(Vec2{rx + laneOff, t});
            B.plan.roadWaypoints.push_back(Vec2{t, rx + laneOff});
        }
    }

    // 25 个互不重叠空间分桶（按区块中线划分）：纯分组容器
    const float bounds[6] = {-233.0f, -168.0f, -56.0f, 56.0f, 168.0f, 233.0f};
    B.plan.sectors.resize(25);
    for (int sx = 0; sx < 5; ++sx) {
        for (int sz = 0; sz < 5; ++sz) {
            TownSector& sec = B.plan.sectors[sx * 5 + sz];
            sec.sx = sx; sec.sz = sz;
            sec.minX = bounds[sx]; sec.maxX = bounds[sx + 1];
            sec.minZ = bounds[sz]; sec.maxZ = bounds[sz + 1];
        }
    }
    for (const auto& b : B.plan.buildings) {
        const float mx = (b.footprint.minX + b.footprint.maxX) * 0.5f;
        const float mz = (b.footprint.minZ + b.footprint.maxZ) * 0.5f;
        int sx = 0, sz = 0;
        while (sx < 4 && mx > bounds[sx + 1]) ++sx;
        while (sz < 4 && mz > bounds[sz + 1]) ++sz;
        B.plan.sectors[sx * 5 + sz].buildings.push_back(b);
    }
    // 薄荷楼正门（(-14,-38.65)，朝 +X 面向街道）前方清出一块门前小广场，避免行道树冠挡住门脸与「薄荷楼」牌匾
    {
        auto inMintForecourt = [](float x, float z) {
            return x > -15.5f && x < -0.5f && std::fabs(z - (-38.65f)) < 4.8f;
        };
        B.plan.trees.erase(std::remove_if(B.plan.trees.begin(), B.plan.trees.end(),
                                          [&](const TreeDef& t) { return inMintForecourt(t.x, t.z); }),
                           B.plan.trees.end());
        B.plan.props.erase(std::remove_if(B.plan.props.begin(), B.plan.props.end(),
                                          [&](const PropSpawn& p) { return inMintForecourt(p.x, p.z); }),
                           B.plan.props.end());
    }
    for (const auto& p : B.plan.props) {
        int sx = 0, sz = 0;
        while (sx < 4 && p.x > bounds[sx + 1]) ++sx;
        while (sz < 4 && p.z > bounds[sz + 1]) ++sz;
        B.plan.sectors[sx * 5 + sz].props.push_back(p);
    }

    return B.plan;
}

const char* curatedDistrictName(float x, float z) {
    static const char* names[4][4] = {
        {"北坡洋房区", "斜阳商店街", "红砖工坊区", "转角塔楼街"},
        {"银杏公园", "钟楼喷泉广场", "中央玻璃商务区", "高层公寓街"},
        {"老城骑楼巷", "樱花庭园", "现代办公区", "糖果色住宅街"},
        {"西南花园住宅", "旧仓库咖啡院", "南郊联排别墅", "东南屋顶花园"}
    };
    // 行按 z 从北(-168)到南(168)、列按 x 从西(-168)到东(168)
    int bi = 0, bj = 0;
    const float centers[4] = {-168.0f, -56.0f, 56.0f, 168.0f};
    float bestX = 1e9f, bestZ = 1e9f;
    for (int i = 0; i < 4; ++i) {
        if (std::fabs(x - centers[i]) < bestX) { bestX = std::fabs(x - centers[i]); bi = i; }
        if (std::fabs(z - centers[i]) < bestZ) { bestZ = std::fabs(z - centers[i]); bj = i; }
    }
    return names[bj][bi];
}

} // namespace city
