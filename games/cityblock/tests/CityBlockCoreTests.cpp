#include "TestFramework.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <set>
#include <map>
#include <fstream>
#include <stdexcept>
#include <vector>

#include "Config.h"

#include "CityRules.h"
#include "Prefab.h"
#include "core/Json.h"
#include "CityWorldGen.h"
#include "InteriorAudit.h"
#include "TownPlan.h"
#include "WalkPhysics.h"
#include "physics/Raycast3D.h"
#include "terrain/TerrainMap.h"
#include "terrain/TerrainSurvey.h"
#include "terrain/Vegetation.h"
#include "settlement/VillagePlan.h"
#include "settlement/VillageHistory.h"

using namespace city;

CuratedTownPlan generateTestTown(bool shellOnly = false) {
    if constexpr (citycfg::TOWN_GRID_BLOCKS <= 64) return generateCuratedTown(shellOnly);

    // 常规玩法断言只需中心 4×4 原版街区；256×256 的全城骨架由 streaming 专项测试覆盖。
    static const CuratedTownPlan skeleton = generateCuratedTownStreaming();
    CuratedTownPlan out;
    auto append = [](auto& dst, const auto& src) { dst.insert(dst.end(), src.begin(), src.end()); };
    constexpr int n = citycfg::TOWN_GRID_BLOCKS;
    for (int sx = n / 2 - 2; sx <= n / 2 + 2; ++sx) {
        for (int sz = n / 2 - 2; sz <= n / 2 + 2; ++sz) {
            CuratedTownPlan part = generateCuratedTownSector(sx, sz, shellOnly);
            TownSector& sec = part.sectors.front();
            append(out.buildings, sec.buildings);
            append(out.props, sec.props);
            append(out.trees, sec.trees);
            append(out.lamps, sec.lamps);
            append(out.decorBoxes, sec.decorBoxes);
            append(out.glowBoxes, sec.glowBoxes);
            append(out.fountains, sec.fountains);
            append(out.clockTowers, sec.clockTowers);
            append(out.umbrellas, sec.umbrellas);
            append(out.siteObstacles, sec.siteObstacles);
            out.sectors.push_back(std::move(sec));
        }
    }
    for (const Vec2& wp : skeleton.roadWaypoints) {
        if (std::fabs(wp.x) <= 500.0f && std::fabs(wp.z) <= 500.0f) out.roadWaypoints.push_back(wp);
    }
    return out;
}

TEST_CASE("city/car moves forward along -Z at yaw zero and steers right toward +X") {
    CarState car;
    car.x = 0.0f; car.z = 0.0f; car.yawDeg = 0.0f; car.speed = 0.0f;
    // 满油门推进 1 秒（60 tick）
    for (int i = 0; i < 60; ++i) stepCar(car, 1.0f, 0.0f, false, 1.0 / 60.0);
    CHECK_TRUE(car.speed > 10.0f);
    CHECK_TRUE(car.z < -5.0f); // 车头 -Z 前进
    CHECK_NEAR(car.x, 0.0f, 1e-3);

    // 右打方向若干 tick：yawDeg 减小，车头向 +X 偏转
    const float xBefore = car.x;
    for (int i = 0; i < 20; ++i) stepCar(car, 0.5f, 1.0f, false, 1.0 / 60.0);
    CHECK_TRUE(car.yawDeg < 0.0f);
    CHECK_TRUE(car.x > xBefore);
}

TEST_CASE("city/car handbrake decelerates faster than coasting and brake-then-reverse works") {
    CarState car1; car1.speed = 20.0f;
    CarState car2; car2.speed = 20.0f;
    for (int i = 0; i < 30; ++i) {
        stepCar(car1, 0.0f, 0.0f, false, 1.0 / 60.0);
        stepCar(car2, 0.0f, 0.0f, true, 1.0 / 60.0);
    }
    CHECK_TRUE(car2.speed < car1.speed);

    // 前进中按 S 先刹停再倒车，速度应转为负
    CarState car3; car3.speed = 10.0f;
    for (int i = 0; i < 90; ++i) stepCar(car3, -1.0f, 0.0f, false, 1.0 / 60.0);
    CHECK_TRUE(car3.speed < 0.0f);
}

TEST_CASE("city/collision pushes circle out of building AABB and slides along wall") {
    std::vector<AABB> walls{{0.0f, -50.0f, 10.0f, 50.0f}}; // x >= 0 的建筑墙，墙左面在 x=0
    CarState car;
    car.x = -0.5f; car.z = 5.0f; car.yawDeg = -90.0f; // 车头朝 +X（-sin(-90)=+1），直撞墙
    car.speed = 20.0f;
    // 模拟本帧位置已越过墙面一部分
    car.x = 0.2f;

    const bool hit = resolveCarCollisions(car, walls, 1.3f, 100.0f);
    CHECK_TRUE(hit);
    CHECK_TRUE(car.lastImpact > 5.0f);
    CHECK_NEAR(car.x, -1.3f, 1e-3); // 被推出到墙面左侧 radius 距离处

    // 斜向贴墙（车头与墙成角）：保留切向滑动，沿 -Z 方向能继续滑走
    CarState slideCar;
    slideCar.x = -1.2f; slideCar.z = 10.0f; slideCar.yawDeg = -45.0f; // 车头 (+0.707, -0.707)
    slideCar.speed = 15.0f;
    resolveCarCollisions(slideCar, walls, 1.3f, 100.0f);
    for (int i = 0; i < 30; ++i) {
        stepCar(slideCar, 0.5f, 0.0f, false, 1.0 / 60.0);
        resolveCarCollisions(slideCar, walls, 1.3f, 100.0f);
        CHECK_TRUE(slideCar.x <= -1.3f + 1e-3f); // 不会穿进墙里
    }
    CHECK_TRUE(slideCar.z < 9.0f); // 沿墙向前滑动了
}

TEST_CASE("city/interaction ray rejects wall occlusion and ignores the target collider") {
    const Vec3f eye{0.0f, 1.66f, 2.0f};
    const Vec3f focus{0.0f, 1.0f, -2.0f};
    const Box3 targetBox{-0.6f, 0.0f, -2.1f, 0.6f, 2.0f, -1.9f};
    const Box3 wall{-1.0f, 0.0f, -0.1f, 1.0f, 2.5f, 0.1f};
    const Box3 wallBehindTarget{-1.0f, 0.0f, -3.1f, 1.0f, 2.5f, -2.9f};
    const Box3 highLintel{-1.0f, 2.2f, -0.1f, 1.0f, 2.5f, 0.1f};

    const auto ray = gameengine::makeSegmentRay3f(
        {eye.x, eye.y, eye.z}, {focus.x, focus.y, focus.z});
    const auto ignoreTarget = [&targetBox](const Box3& box) {
        return box.minX == targetBox.minX && box.minY == targetBox.minY && box.minZ == targetBox.minZ &&
               box.maxX == targetBox.maxX && box.maxY == targetBox.maxY && box.maxZ == targetBox.maxZ;
    };
    CHECK_FALSE(gameengine::raycastClosestAabb(ray, std::vector<Box3>{targetBox}, ignoreTarget).hit);
    CHECK_TRUE(gameengine::raycastClosestAabb(ray, std::vector<Box3>{targetBox}).hit);
    const auto wallHit = gameengine::raycastClosestAabb(
        ray, std::vector<Box3>{wall, targetBox}, ignoreTarget);
    CHECK_TRUE(wallHit.hit);
    CHECK_EQ(wallHit.colliderIndex, static_cast<std::size_t>(0));
    CHECK_FALSE(gameengine::raycastClosestAabb(
        ray, std::vector<Box3>{wallBehindTarget, targetBox}, ignoreTarget).hit);
    CHECK_FALSE(gameengine::raycastClosestAabb(
        ray, std::vector<Box3>{highLintel, targetBox}, ignoreTarget).hit);
}

TEST_CASE("city/interaction effect origin leaves the target surface toward the viewer") {
    const Vec3f focus{0.0f, 1.0f, 0.0f};
    const Box3 targetBox{-0.6f, 0.0f, -0.2f, 0.6f, 2.0f, 0.2f};

    const Vec3f front = interactionEffectOrigin(focus, {0.0f, 1.0f, 2.0f}, {targetBox});
    CHECK_TRUE(front.z > targetBox.maxZ + 0.10f);
    CHECK_NEAR(front.x, 0.0f, 1e-5f);
    CHECK_NEAR(front.y, 1.0f, 1e-5f);

    const Vec3f back = interactionEffectOrigin(focus, {0.0f, 1.0f, -2.0f}, {targetBox});
    CHECK_TRUE(back.z < targetBox.minZ - 0.10f);

    const Vec3f noCollider = interactionEffectOrigin(focus, {2.0f, 1.0f, 0.0f}, {});
    CHECK_TRUE(noCollider.x > focus.x + 0.30f); // 橘猫等非实心交互物也不能把特效埋在原点
}

TEST_CASE("city/mission pickup -> delivery rewards money and spawns next pair; timeout reassigns") {
    std::vector<Vec2> waypoints;
    for (int i = 0; i < 8; ++i) waypoints.push_back({static_cast<float>(i * 30), 0.0f});

    DeliveryMission mission;
    mission.reset(waypoints, 12345u, {0.0f, 0.0f});
    CHECK_FALSE(mission.carrying);
    CHECK_EQ(mission.money, 0);
    CHECK_NEAR(mission.timeLeft, mission.orderTimeLimit, 1e-4);

    // 把车移到取货点 -> 触发取货
    const Vec2 p = mission.pickup;
    MissionEvents ev1 = mission.update(0.016, p, waypoints);
    CHECK_TRUE(ev1.pickedUp);
    CHECK_TRUE(mission.carrying);

    // 把车移到送货点 -> 触发交付并自动切下一单
    const Vec2 d = mission.dropoff;
    MissionEvents ev2 = mission.update(0.016, d, waypoints);
    CHECK_TRUE(ev2.delivered);
    CHECK_TRUE(ev2.reward > 50);
    CHECK_EQ(mission.money, ev2.reward);
    CHECK_EQ(mission.deliveredCount, 1);
    CHECK_FALSE(mission.carrying); // 下一单重置为待取货

    // 耗尽倒计时 -> 触发超时重派，本金不减少
    const int moneyBefore = mission.money;
    MissionEvents ev3 = mission.update(mission.timeLeft + 1.0, {0.0f, 0.0f}, waypoints);
    CHECK_TRUE(ev3.timedOut);
    CHECK_EQ(mission.money, moneyBefore);
    CHECK_NEAR(mission.timeLeft, mission.orderTimeLimit, 1e-4);
}

namespace {
    int g_visualPenFrames = 0;

    int countVisualPenetration(const BuildingInstance& b, const WalkerState& w) {
        const float yLo = w.y + WALK_STEP_UP, yHi = w.y + WALKER_HEIGHT;
        const float r = WALKER_RADIUS;
        int hits = 0;
        for (int pass = 0; pass < 2; ++pass) {
        const auto& boxList = (pass == 0) ? b.interiorBoxes : b.furnitureBoxes;
        for (const auto& cb : boxList) {
            const auto& box = cb.box;
            if (box.maxY <= yLo || box.minY >= yHi) continue;
            const float cx = std::clamp(w.x, box.minX, box.maxX);
            const float cz = std::clamp(w.z, box.minZ, box.maxZ);
            const float dx = w.x - cx, dz = w.z - cz;
            if (dx * dx + dz * dz < r * r) ++hits;
        }
        }
        return hits;
    }

    Box3 bBox(const BuildingInstance& b, float x0, float z0, float x1, float z1, float y0, float y1) {
        return b.localBoxToWorld(x0, z0, x1, z1, y0, y1);
    }

    float laneACenterX(const BuildingInstance& b) {
        const float innerX0 = CORR_W + PART_T * 0.5f, splitX = (CORR_W + b.lw) * 0.5f;
        return (innerX0 + splitX) * 0.5f;
    }
    float laneBCenterX(const BuildingInstance& b) {
        const float innerX1 = b.lw - PART_T * 0.5f, splitX = (CORR_W + b.lw) * 0.5f;
        return (splitX + innerX1) * 0.5f;
    }

    bool walkToLocal(const BuildingInstance& b, WalkerState& w, float lx, float lz,
                     float speed = 3.3f, float timeoutSec = 14.0f, float tol = 0.18f) {
        float tx, tz;
        b.localToWorld(lx, lz, tx, tz);
        const int maxSteps = static_cast<int>(timeoutSec * 60.0f);
        for (int i = 0; i < maxSteps; ++i) {
            const float dx = tx - w.x, dz = tz - w.z;
            const float d = std::sqrt(dx * dx + dz * dz);
            if (d < tol) return true;
            const float sp = std::min(speed, d * 4.5f);
            WalkerInput in;
            in.velX = dx / d * sp;
            in.velZ = dz / d * sp;
            in.jump = false;
            stepWalker(w, in, 1.0 / 60.0, b.supportBoxes, b.ramps, b.blockers,
                       groundHeightAtCity(w.x, w.z));
            g_visualPenFrames += countVisualPenetration(b, w);
        }
        return false;
    }

    WalkerState makeWalkerAtLocal(const BuildingInstance& b, float lx, float lz, float y) {
        WalkerState w{};
        b.localToWorld(lx, lz, w.x, w.z);
        w.y = y;
        w.vy = 0.0f;
        w.grounded = true;
        return w;
    }

    BuildingSpec makeTestSpec(float iw, float id, int rot, int floors, uint32_t seed) {
        BuildingSpec s{};
        s.uid = 0;
        s.seed = seed;
        s.cx = 56.0f; s.cz = 56.0f;
        s.iw = iw; s.id = id; s.rot = rot; s.floors = floors;
        s.groundKind = static_cast<BuildingKind>(seed % 5);
        s.upperKind = static_cast<BuildingKind>((seed + 2) % 5);
        return s;
    }

    int leftRowCount(const BuildingInstance& b) {
        return (b.id - STAIR_SD) >= 14.2f ? 3 : 2;
    }

    std::vector<Vec2> localPathToRoomFromCorridor(const BuildingInstance& b, int roomLocalIdx) {
        const int k = leftRowCount(b);
        std::vector<Vec2> path;
        if (roomLocalIdx < k) {
            // 左列房间：走廊 -> 走廊门 -> 房间中心
            const auto& rm = b.roomsLocal[static_cast<size_t>(roomLocalIdx)];
            const float zc = (rm.z0 + rm.z1) * 0.5f;
            path.push_back({CORR_W * 0.5f, zc});
            path.push_back({CORR_W + 0.95f, zc});
            path.push_back({(rm.x0 + rm.x1) * 0.5f, (rm.z0 + rm.z1) * 0.5f});
        } else if (roomLocalIdx < 2 * k + 1) {
            const int j = roomLocalIdx - k; // 右列 R_j
            if (j >= 1) {
                const auto& lm = b.roomsLocal[static_cast<size_t>(j - 1)]; // 左列伙伴 L_{j-1}
                const float zc = (lm.z0 + lm.z1) * 0.5f;
                const auto& rm = b.roomsLocal[static_cast<size_t>(roomLocalIdx)];
                path.push_back({CORR_W * 0.5f, zc});
                path.push_back({CORR_W + 0.95f, zc}); // 进左列伙伴
                path.push_back({b.lw - 0.95f, zc});
                path.push_back({b.lw + 0.95f, zc});   // 穿过 x=lw 连通门
                path.push_back({(rm.x0 + rm.x1) * 0.5f, (rm.z0 + rm.z1) * 0.5f});
            } else {
                // R_0：先按 R_1 路线走到 R_1 中心，再穿 z=STAIR_SD 门进 R_0
                path = localPathToRoomFromCorridor(b, k + 1);
                const float rxMid = (b.lw + b.iw) * 0.5f;
                path.push_back({rxMid, STAIR_SD + 0.95f});
                path.push_back({rxMid, STAIR_SD - 0.95f});
                const auto& r0 = b.roomsLocal[static_cast<size_t>(k)];
                path.push_back({(r0.x0 + r0.x1) * 0.5f, (r0.z0 + r0.z1) * 0.5f});
            }
        }
        return path;
    }

    bool walkLocalPath(const BuildingInstance& b, WalkerState& w, const std::vector<Vec2>& path) {
        for (const auto& p : path) {
            if (!walkToLocal(b, w, p.x, p.z)) return false;
        }
        return true;
    }
}

TEST_CASE("city/open-world chunks are deterministic, tile cleanly and keep roads clear") {
    const ChunkData a = generateChunkData(0, 0, 777u);
    const ChunkData b = generateChunkData(0, 0, 777u);
    const ChunkData neighbor = generateChunkData(1, 0, 777u);
    CHECK_EQ(a.buildings.size(), b.buildings.size());
    CHECK_EQ(a.props.size(), b.props.size());
    CHECK_TRUE(!a.buildings.empty());
    CHECK_NEAR(a.maxX, neighbor.minX, 1e-4f);
    CHECK_NEAR(a.maxZ - a.minZ, CHUNK_PITCH, 1e-4f);

    for (int ci = -1; ci <= 1; ++ci) {
        for (int cj = -1; cj <= 1; ++cj) {
            const ChunkData cd = generateChunkData(ci, cj, 4242u);
            for (size_t i = 0; i < cd.buildings.size(); ++i) {
                const AABB& f = cd.buildings[i].footprint;
                for (size_t j = i + 1; j < cd.buildings.size(); ++j) {
                    const AABB& g = cd.buildings[j].footprint;
                    const bool overlap = f.minX < g.maxX && f.maxX > g.minX && f.minZ < g.maxZ && f.maxZ > g.minZ;
                    CHECK_FALSE(overlap);
                }
                // 外墙外沿四边中点都不应落在马路上（建筑不占道、门都在人行道/小巷侧）
                const float mx = (f.minX + f.maxX) * 0.5f, mz = (f.minZ + f.maxZ) * 0.5f;
                CHECK_NEAR(groundHeightAtCity(f.minX, mz), SIDEWALK_Y, 1e-4f);
                CHECK_NEAR(groundHeightAtCity(f.maxX, mz), SIDEWALK_Y, 1e-4f);
                CHECK_NEAR(groundHeightAtCity(mx, f.minZ), SIDEWALK_Y, 1e-4f);
                CHECK_NEAR(groundHeightAtCity(mx, f.maxZ), SIDEWALK_Y, 1e-4f);
            }
        }
    }

    const auto wps = generateRoadWaypointsNear(10.0f, 10.0f, 2);
    CHECK_TRUE(wps.size() > 20u);
    for (const auto& wp : wps) {
        CHECK_NEAR(groundHeightAtCity(wp.x, wp.z), ROAD_Y, 1e-4f);
    }
}

TEST_CASE("city/exterior doors and corridor connect on ground floor across sizes and rotations") {
    const float iws[3] = {16.0f, 20.0f, 23.0f};
    const float ids[2] = {20.0f, 25.0f};
    int idx = 0;
    for (float iw : iws) {
        for (float id : ids) {
            for (int rot = 0; rot < 4; ++rot) {
                const BuildingInstance b = generateBuilding(makeTestSpec(iw, id, rot, 3, 1000u + static_cast<uint32_t>(idx++ * 37)));
                CHECK_EQ(b.exteriorDoorPoints.size(), 3u);
                WalkerState w{};
                w.x = b.exteriorDoorPoints[0].x; w.z = b.exteriorDoorPoints[0].z;
                w.y = b.exteriorDoorPoints[0].y; w.grounded = true;

                // 南门 -> 走廊 -> 北门出楼
                CHECK_TRUE(walkToLocal(b, w, CORR_W * 0.5f, b.id - 1.0f));
                CHECK_TRUE(walkToLocal(b, w, CORR_W * 0.5f, STAIR_SD + 1.2f));
                CHECK_NEAR(w.y, INTERIOR_FLOOR_Y0, 0.06f);
                CHECK_TRUE(walkToLocal(b, w, CORR_W * 0.5f, 1.0f));
                const float nx = b.exteriorDoorPoints[1].x, nz = b.exteriorDoorPoints[1].z;
                // 北门门外点直接走世界坐标（已接近门外，先走到走廊北端即可证明穿过门洞）
                WalkerInput outIn;
                for (int s = 0; s < 600; ++s) {
                    const float dx = nx - w.x, dz = nz - w.z;
                    if (std::sqrt(dx * dx + dz * dz) < 0.6f) break;
                    outIn.velX = dx * 2.5f; outIn.velZ = dz * 2.5f;
                    stepWalker(w, outIn, 1.0 / 60.0, b.supportBoxes, b.ramps, b.blockers, groundHeightAtCity(w.x, w.z));
                }
                CHECK_NEAR(w.x, nx, 1.2f);
                CHECK_NEAR(w.z, nz, 1.2f);

                // 西侧门外部 -> 走廊中部
                WalkerState w2{};
                w2.x = b.exteriorDoorPoints[2].x; w2.z = b.exteriorDoorPoints[2].z;
                w2.y = b.exteriorDoorPoints[2].y; w2.grounded = true;
                const float zSide = STAIR_SD + (b.id - STAIR_SD) * 0.5f;
                CHECK_TRUE(walkToLocal(b, w2, CORR_W * 0.5f, zSide, 3.0f, 12.0f, 0.55f));
            }
        }
    }
}

TEST_CASE("city/walker climbs and descends double-return stairs cleanly without visual penetration") {
    g_visualPenFrames = 0;
    for (int rot = 0; rot < 4; ++rot) {
        const BuildingInstance b = generateBuilding(makeTestSpec(rot % 2 == 0 ? 23.0f : 16.0f,
                                                                 rot < 2 ? 25.0f : 20.0f,
                                                                 rot, 3 + (rot % 3), 5000u + static_cast<uint32_t>(rot)));
        const float laneAx = laneACenterX(b), laneBx = laneBCenterX(b);
        const float stairDoorZ = STAIR_SD - STAIR_LAND_S * 0.5f;
        const float zTopMid = STAIR_LAND_N - 0.5f; // 平台深处 z=1.3，完全站在 ml 平台上

        WalkerState w = makeWalkerAtLocal(b, CORR_W * 0.5f, b.id - 1.5f, INTERIOR_FLOOR_Y0);
        for (int m = 0; m < b.floors - 1; ++m) {
            const float expectMidY = INTERIOR_FLOOR_Y0 + m * FLOOR_H + FLOOR_H * 0.5f;
            const float expectNextY = INTERIOR_FLOOR_Y0 + (m + 1) * FLOOR_H;
            CHECK_TRUE(walkToLocal(b, w, CORR_W * 0.5f, stairDoorZ));
            CHECK_TRUE(walkToLocal(b, w, CORR_W + 0.85f, stairDoorZ));
            CHECK_TRUE(walkToLocal(b, w, laneAx, stairDoorZ));
            CHECK_TRUE(walkToLocal(b, w, laneAx, zTopMid));
            CHECK_NEAR(w.y, expectMidY, 0.12f);
            CHECK_TRUE(walkToLocal(b, w, laneBx, zTopMid));
            CHECK_TRUE(walkToLocal(b, w, laneBx, STAIR_SD - 1.0f));
            CHECK_TRUE(walkToLocal(b, w, CORR_W + 0.85f, stairDoorZ));
            CHECK_TRUE(walkToLocal(b, w, CORR_W * 0.5f, stairDoorZ));
            CHECK_NEAR(w.y, expectNextY, 0.08f);
            CHECK_TRUE(w.grounded);
        }

        // 顶楼逐层走回 1 楼（下楼也走真实台阶）
        for (int m = b.floors - 1; m >= 1; --m) {
            const float expectDownY = INTERIOR_FLOOR_Y0 + (m - 1) * FLOOR_H;
            CHECK_TRUE(walkToLocal(b, w, CORR_W + 0.85f, stairDoorZ));
            CHECK_TRUE(walkToLocal(b, w, laneBx, stairDoorZ));
            CHECK_TRUE(walkToLocal(b, w, laneBx, zTopMid));
            CHECK_NEAR(w.y, INTERIOR_FLOOR_Y0 + (m - 1) * FLOOR_H + FLOOR_H * 0.5f, 0.15f);
            CHECK_TRUE(walkToLocal(b, w, laneAx, zTopMid));
            CHECK_TRUE(walkToLocal(b, w, laneAx, stairDoorZ));
            CHECK_TRUE(walkToLocal(b, w, CORR_W + 0.85f, stairDoorZ));
            CHECK_TRUE(walkToLocal(b, w, CORR_W * 0.5f, stairDoorZ));
            CHECK_NEAR(w.y, expectDownY, 0.10f);
            CHECK_TRUE(w.grounded);
        }

        // 一楼与顶层分别验证走进每一间房间
        const int k = leftRowCount(b);
        const int roomCount = static_cast<int>(b.roomsLocal.size());
        CHECK_EQ(roomCount, 2 * k + 1);
        for (int storey : {0, b.floors - 1}) {
            const float storeyY = INTERIOR_FLOOR_Y0 + storey * FLOOR_H;
            for (int ri = 0; ri < roomCount; ++ri) {
                WalkerState wr = makeWalkerAtLocal(b, CORR_W * 0.5f, STAIR_SD + 2.5f, storeyY);
                const auto path = localPathToRoomFromCorridor(b, ri);
                CHECK_TRUE(!path.empty());
                CHECK_TRUE(walkLocalPath(b, wr, path));
            }
        }
    }

    // 故意从楼梯厅斜着硬撞 B 跑台阶侧壁，全程身体不得穿进可见台阶盒
    for (int seed = 1; seed <= 6; ++seed) {
        const BuildingInstance b = generateBuilding(makeTestSpec(16.0f + seed * 0.7f, 21.0f, seed % 4, 3, 7000u + seed));
        WalkerState w = makeWalkerAtLocal(b, CORR_W + 0.6f, STAIR_SD - STAIR_LAND_S * 0.5f, INTERIOR_FLOOR_Y0);
        const float laneBx = laneBCenterX(b);
        for (int i = 0; i < 360; ++i) {
            float tx, tz;
            b.localToWorld(laneBx, 3.0f, tx, tz);
            const float dx = tx - w.x, dz = tz - w.z;
            WalkerInput in{dx * 2.0f, dz * 2.0f, false};
            stepWalker(w, in, 1.0 / 60.0, b.supportBoxes, b.ramps, b.blockers, groundHeightAtCity(w.x, w.z));
            g_visualPenFrames += countVisualPenetration(b, w);
        }
    }

    std::printf("  [stairs] total visual-penetration frames across climb/descent/rooms/side-crash = %d\n", g_visualPenFrames);
    CHECK_EQ(g_visualPenFrames, 0);
}

TEST_CASE("city/solid interior walls block walker and mission far target reassignment keeps money") {
    const BuildingInstance b = generateBuilding(makeTestSpec(20.0f, 23.0f, 2, 3, 9123u));
    WalkerState w = makeWalkerAtLocal(b, CORR_W + 1.6f, 3.0f, INTERIOR_FLOOR_Y0); // 楼梯间内、z=3 实心隔墙内侧
    float wx0, wz0, wx1, wz1;
    b.localToWorld(CORR_W + 1.6f, 3.0f, wx0, wz0);
    b.localToWorld(CORR_W - 2.0f, 3.0f, wx1, wz1); // 目标在走廊西墙一侧，中间隔着实心墙 x=CORR_W
    WalkerInput in;
    in.velX = (wx1 - wx0) * 1.5f;
    in.velZ = (wz1 - wz0) * 1.5f;
    for (int i = 0; i < 180; ++i) {
        stepWalker(w, in, 1.0 / 60.0, b.supportBoxes, b.ramps, b.blockers, groundHeightAtCity(w.x, w.z));
    }
    float outLx, outLz;
    b.worldToLocal(w.x, w.z, outLx, outLz);
    CHECK_TRUE(outLx > CORR_W + WALKER_RADIUS - 0.03f); // 没能穿墙进走廊

    std::vector<Vec2> farWps{{3000.0f, 3000.0f}, {3060.0f, 3000.0f}, {3100.0f, 3020.0f}};
    DeliveryMission m;
    m.reset(farWps, 99u, {0.0f, 0.0f});
    m.money = 250;
    const int moneyBefore = m.money;
    m.update(0.016, {2950.0f, 2980.0f}, farWps);
    CHECK_EQ(m.money, moneyBefore);
    CHECK_TRUE(m.distanceToTarget({2950.0f, 2980.0f}) < m.maxTargetRange);
}

TEST_CASE("city/curated town is fixed, non-repetitive and buildings never overlap or occupy roads") {
    const CuratedTownPlan a = generateTestTown();
    const CuratedTownPlan b = generateTestTown();
    CHECK_TRUE(a.buildings.size() >= 40);
    CHECK_EQ(a.buildings.size(), b.buildings.size());
    CHECK_EQ(a.roadWaypoints.size() > 100, true);

    std::set<int> styles;
    std::set<int> floorCounts;
    std::set<uint64_t> sigs, positions;
    for (size_t i = 0; i < a.buildings.size(); ++i) {
        const auto& bb = a.buildings[i];
        styles.insert(static_cast<int>(bb.facadeStyle));
        floorCounts.insert(bb.floors);
        uint64_t sig = static_cast<uint64_t>(static_cast<int>(bb.facadeStyle)) |
                       (static_cast<uint64_t>(bb.floors) << 8) |
                       (static_cast<uint64_t>(static_cast<int>(bb.wallR * 100.0f)) << 16);
        sigs.insert(sig);
        uint64_t posKey = (static_cast<uint64_t>(static_cast<int>(std::round(bb.cx * 10))) & 0xFFFFFFFFull) |
                          ((static_cast<uint64_t>(static_cast<int>(std::round(bb.cz * 10))) & 0xFFFFFFFFull) << 32);
        positions.insert(posKey);
        CHECK_EQ(a.buildings[i].cx, b.buildings[i].cx);
        CHECK_EQ(a.buildings[i].footprint.minX, b.buildings[i].footprint.minX);

        // 楼外沿四角与所有外门点都必须落在人行道/地块地面上，不能压马路沥青
        const auto& fp = bb.footprint;
        CHECK_TRUE(groundHeightAtCity(fp.minX, fp.minZ) == SIDEWALK_Y);
        CHECK_TRUE(groundHeightAtCity(fp.maxX, fp.minZ) == SIDEWALK_Y);
        CHECK_TRUE(groundHeightAtCity(fp.minX, fp.maxZ) == SIDEWALK_Y);
        CHECK_TRUE(groundHeightAtCity(fp.maxX, fp.maxZ) == SIDEWALK_Y);
        CHECK_TRUE(fp.minX > -(citycfg::TOWN_BOUND + 1.0f) && fp.maxX < citycfg::TOWN_BOUND + 1.0f &&
                       fp.minZ > -(citycfg::TOWN_BOUND + 1.0f) && fp.maxZ < citycfg::TOWN_BOUND + 1.0f);
        for (const auto& dp : bb.exteriorDoorPoints) {
            CHECK_TRUE(groundHeightAtCity(dp.x, dp.z) == SIDEWALK_Y);
        }
    }
    CHECK_TRUE(styles.size() >= 6);       // 至少 6 种不同立面风格
    CHECK_TRUE(floorCounts.size() >= 6);  // 至少 6 档不同层数
    CHECK_TRUE(sigs.size() >= 35);        // 大量不同外观特征组合
    CHECK_EQ(positions.size(), a.buildings.size()); // 位置绝不重复

    // 任意两栋楼外轮廓至少留 1.5m 巷道/庭院间距，绝不相交
    for (size_t i = 0; i < a.buildings.size(); ++i) {
        for (size_t j = i + 1; j < a.buildings.size(); ++j) {
            const auto& p = a.buildings[i].footprint;
            const auto& q = a.buildings[j].footprint;
            const bool separated = (p.maxX + 1.5f <= q.minX) || (q.maxX + 1.5f <= p.minX) ||
                                   (p.maxZ + 1.5f <= q.minZ) || (q.maxZ + 1.5f <= p.minZ);
            if (!separated) {
                std::printf("OVERLAP pair %zu(%.1f,%.1f) [% .1f,%.1f]x[% .1f,%.1f] and %zu(%.1f,%.1f) [% .1f,%.1f]x[% .1f,%.1f]\n",
                            i, a.buildings[i].cx, a.buildings[i].cz, p.minX, p.maxX, p.minZ, p.maxZ,
                            j, a.buildings[j].cx, a.buildings[j].cz, q.minX, q.maxX, q.minZ, q.maxZ);
            }
            CHECK_TRUE(separated);
        }
    }

    // 行道树与庭园树主干均不得插进楼体外轮廓
    for (const auto& t : a.trees) {
        for (const auto& b : a.buildings) {
            const auto& fp = b.footprint;
            const bool inside = (t.x > fp.minX - 0.5f && t.x < fp.maxX + 0.5f &&
                                 t.z > fp.minZ - 0.5f && t.z < fp.maxZ + 0.5f);
            CHECK_FALSE(inside);
        }
    }

    // 快递路点全部在城内沥青道路上
    for (const auto& wp : a.roadWaypoints) {
        CHECK_TRUE(std::fabs(wp.x) < citycfg::TOWN_BOUND - 3.0f && std::fabs(wp.z) < citycfg::TOWN_BOUND - 3.0f);
        CHECK_TRUE(groundHeightAtCity(wp.x, wp.z) == ROAD_Y);
    }
}

TEST_CASE("city/shell-only buildings keep exterior and regenerate identical full data") {
    const CuratedTownPlan shells = generateTestTown(true);
    const CuratedTownPlan full = generateTestTown(false);
    CHECK_EQ(shells.buildings.size(), full.buildings.size());
    const size_t n = std::min(shells.buildings.size(), full.buildings.size());
    // 分桶资源数量守恒（树/灯/装饰/喷泉/钟楼/障碍全部归入分桶，供流式外观网格使用）
    size_t bt = 0, bl = 0, bd = 0, bg = 0, bf = 0, bc = 0, bo = 0;
    for (const auto& sec : shells.sectors) {
        bt += sec.trees.size(); bl += sec.lamps.size(); bd += sec.decorBoxes.size(); bg += sec.glowBoxes.size();
        bf += sec.fountains.size(); bc += sec.clockTowers.size(); bo += sec.siteObstacles.size();
    }
    CHECK_EQ(bt, shells.trees.size());
    CHECK_EQ(bl, shells.lamps.size());
    CHECK_EQ(bd, shells.decorBoxes.size());
    CHECK_EQ(bg, shells.glowBoxes.size());
    CHECK_EQ(bf, shells.fountains.size());
    CHECK_EQ(bc, shells.clockTowers.size());
    CHECK_EQ(bo, shells.siteObstacles.size());

    const size_t sample = std::min<size_t>(n, 40);
    for (size_t i = 0; i < sample; ++i) {
        const BuildingInstance& sh = shells.buildings[i];
        const BuildingInstance& fu = full.buildings[i];
        CHECK_EQ(sh.uid, fu.uid);
        CHECK_EQ(sh.seed, fu.seed);
        CHECK_EQ(sh.footprint.minX, fu.footprint.minX);
        CHECK_EQ(sh.footprint.maxX, fu.footprint.maxX);
        CHECK_EQ(sh.wallBoxes.size(), fu.wallBoxes.size());               // 外壳与完整楼外墙一致
        CHECK_EQ(sh.exteriorBoxes.size(), fu.exteriorBoxes.size());
        CHECK_EQ(sh.exteriorDoorPoints.size(), fu.exteriorDoorPoints.size());
        CHECK_TRUE(sh.interiorBoxes.empty());                              // 外壳不含任何室内数据
        CHECK_TRUE(sh.roomsLocal.empty());
        CHECK_TRUE(sh.supportBoxes.empty());
        CHECK_TRUE(sh.lampPoints.empty());
        // 外壳按同参数重建完整楼：确定性还原，供走近补全
        const BuildingInstance re = generateBuilding(buildingSpecFromInstance(sh));
        CHECK_EQ(re.roomsLocal.size(), fu.roomsLocal.size());
        CHECK_EQ(re.interiorBoxes.size(), fu.interiorBoxes.size());
        CHECK_EQ(re.blockers.size(), fu.blockers.size());
        CHECK_EQ(re.supportBoxes.size(), fu.supportBoxes.size());
        CHECK_EQ(re.lampPoints.size(), fu.lampPoints.size());
        CHECK_EQ(re.roomDoorPtsLocal.size(), fu.roomDoorPtsLocal.size());
    }
}

TEST_CASE("city/streaming sector generation matches full town and keeps stable seeds") {
    const CuratedTownPlan skeleton = generateCuratedTownStreaming();
    CHECK_TRUE(skeleton.buildings.empty());
    CHECK_TRUE(skeleton.trees.empty());
    CHECK_TRUE(skeleton.lamps.empty());
    for (const auto& sec : skeleton.sectors) {
        CHECK_FALSE(sec.generated);
        CHECK_TRUE(sec.buildings.empty());
        CHECK_TRUE(sec.trees.empty());
        CHECK_TRUE(sec.props.empty());
    }

    const int n = citycfg::TOWN_GRID_BLOCKS;
    CHECK_EQ(skeleton.sectors.size(), static_cast<size_t>((n + 1) * (n + 1)));
    CHECK_TRUE(skeleton.roadWaypoints.size() > 100);
    if constexpr (n > 64) {
        // 超大城市不做全城展开；验证骨架规模和两个极端分桶可独立生成。
        for (const auto& sample : {std::pair<int, int>{0, 0}, {n / 2, n / 2}, {n, n}}) {
            const CuratedTownPlan lazy = generateCuratedTownSector(sample.first, sample.second, true);
            CHECK_EQ(lazy.sectors.size(), static_cast<size_t>(1));
            CHECK_TRUE(lazy.sectors.front().generated);
            CHECK_FALSE(lazy.sectors.front().buildings.empty());
            CHECK_FALSE(lazy.sectors.front().trees.empty());
        }
        return;
    }
    const CuratedTownPlan full = generateTestTown(true);
    CHECK_EQ(skeleton.roadWaypoints.size(), full.roadWaypoints.size());
    const int samples[][2] = {{0, 0}, {n / 2, n / 2}, {n, n}, {n / 3, n * 2 / 3}};
    for (const auto& sample : samples) {
        const int sx = sample[0], sz = sample[1];
        const CuratedTownPlan lazy = generateCuratedTownSector(sx, sz, true);
        CHECK_EQ(lazy.sectors.size(), static_cast<size_t>(1));
        const TownSector& actual = lazy.sectors.front();
        const TownSector& expected = full.sectors[static_cast<size_t>(sx) * (n + 1) + sz];
        CHECK_TRUE(actual.generated);
        CHECK_EQ(actual.sx, expected.sx);
        CHECK_EQ(actual.sz, expected.sz);
        CHECK_EQ(actual.minX, expected.minX);
        CHECK_EQ(actual.maxZ, expected.maxZ);
        CHECK_EQ(actual.buildings.size(), expected.buildings.size());
        if (actual.props.size() != expected.props.size()) {
            std::printf("sector %d,%d props lazy=%zu full=%zu\n", sx, sz, actual.props.size(), expected.props.size());
            for (const auto& prop : actual.props) std::printf("  lazy %.3f %.3f\n", prop.x, prop.z);
            for (const auto& prop : expected.props) std::printf("  full %.3f %.3f\n", prop.x, prop.z);
        }
        CHECK_EQ(actual.props.size(), expected.props.size());
        CHECK_EQ(actual.trees.size(), expected.trees.size());
        CHECK_EQ(actual.lamps.size(), expected.lamps.size());
        CHECK_EQ(actual.decorBoxes.size(), expected.decorBoxes.size());
        CHECK_EQ(actual.glowBoxes.size(), expected.glowBoxes.size());
        CHECK_EQ(actual.fountains.size(), expected.fountains.size());
        CHECK_EQ(actual.clockTowers.size(), expected.clockTowers.size());
        CHECK_EQ(actual.umbrellas.size(), expected.umbrellas.size());
        CHECK_EQ(actual.siteObstacles.size(), expected.siteObstacles.size());
        for (size_t i = 0; i < actual.buildings.size(); ++i) {
            CHECK_EQ(actual.buildings[i].uid, expected.buildings[i].uid);
            CHECK_EQ(actual.buildings[i].seed, expected.buildings[i].seed);
            CHECK_EQ(actual.buildings[i].cx, expected.buildings[i].cx);
            CHECK_EQ(actual.buildings[i].cz, expected.buildings[i].cz);
            CHECK_EQ(actual.buildings[i].wallBoxes.size(), expected.buildings[i].wallBoxes.size());
        }
    }
}

TEST_CASE("city/curated high-rise 8F and mixed styles keep stairs and rooms walkable") {
    CuratedTownPlan plan = generateTestTown();
    int tested = 0;
    bool testedEight = false;
    std::set<int> testedStyles;
    for (const auto& b : plan.buildings) {
        const bool need = (b.floors >= 8 && !testedEight) ||
                          (b.facadeStyle != FacadeStyle::Standard && !testedStyles.contains(static_cast<int>(b.facadeStyle)));
        if (!need) continue;
        if (b.floors >= 8) testedEight = true;
        testedStyles.insert(static_cast<int>(b.facadeStyle));

        const float laneAx = laneACenterX(b), laneBx = laneBCenterX(b);
        const float stairDoorZ = STAIR_SD - STAIR_LAND_S * 0.5f, zTopMid = STAIR_LAND_N - 0.5f;
        WalkerState w = makeWalkerAtLocal(b, CORR_W * 0.5f, b.id - 1.5f, INTERIOR_FLOOR_Y0);
        for (int m = 0; m < b.floors - 1; ++m) {
            CHECK_TRUE(walkToLocal(b, w, CORR_W * 0.5f, stairDoorZ));
            CHECK_TRUE(walkToLocal(b, w, CORR_W + 0.85f, stairDoorZ));
            CHECK_TRUE(walkToLocal(b, w, laneAx, stairDoorZ));
            CHECK_TRUE(walkToLocal(b, w, laneAx, zTopMid));
            CHECK_TRUE(walkToLocal(b, w, laneBx, zTopMid));
            CHECK_TRUE(walkToLocal(b, w, laneBx, STAIR_SD - 1.0f));
            CHECK_TRUE(walkToLocal(b, w, CORR_W + 0.85f, stairDoorZ));
            CHECK_TRUE(walkToLocal(b, w, CORR_W * 0.5f, stairDoorZ));
        }
        const float expectY = INTERIOR_FLOOR_Y0 + (b.floors - 1) * FLOOR_H;
        CHECK_NEAR(w.y, expectY, 0.12f);
        ++tested;
        if (tested >= 10) break;
    }
    CHECK_TRUE(testedEight);
    CHECK_TRUE(tested >= 7);
}


TEST_CASE("city/InteriorAudit catches furniture blockage, hanging beams and visual-only solids") {
    int checked = 0;
    for (int i = 0; i < 24; ++i) {
        const BuildingInstance b = generateBuilding(makeTestSpec(15.5f + (i % 5) * 1.8f, 19.5f + (i % 4) * 1.5f,
                                                                 i % 4, 2 + (i % 7), 3300u + static_cast<uint32_t>(i * 53)));
        CHECK_TRUE(auditBuildingStructure(b).empty());
        ++checked;
    }
    CHECK_TRUE(checked == 24);

    const BuildingInstance base = generateBuilding(makeTestSpec(20.0f, 22.0f, 1, 3, 8899u));

    // 反例 1：塞一件可见但没登记碰撞的盒子 -> 抓出 visual_without_collider
    {
        BuildingInstance bad = base;
        Box3 ghost = bBox(bad, 2.0f, 10.0f, 2.6f, 10.6f, INTERIOR_FLOOR_Y0, INTERIOR_FLOOR_Y0 + 1.2f);
        bad.interiorBoxes.push_back(ColoredBox{ghost, 0.5f, 0.5f, 0.5f, 1.0f});
        const auto issues = auditBuildingStructure(bad);
        bool hit = false;
        for (const auto& is : issues) if (is.kind == "visual_without_collider") hit = true;
        CHECK_TRUE(hit);
    }
    // 反例 2：往走廊净区塞挡路箱子 -> 抓出 clearance_blocked
    {
        BuildingInstance bad = base;
        Box3 block = bBox(bad, CORR_W * 0.5f - 0.4f, 12.0f, CORR_W * 0.5f + 0.4f, 12.8f, INTERIOR_FLOOR_Y0, INTERIOR_FLOOR_Y0 + 1.4f);
        bad.blockers.push_back(block);
        bad.interiorBoxes.push_back(ColoredBox{block, 0.5f, 0.5f, 0.5f, 1.0f});
        const auto issues = auditBuildingStructure(bad);
        bool hit = false;
        for (const auto& is : issues) if (is.kind == "clearance_blocked") hit = true;
        CHECK_TRUE(hit);
    }
    // 反例 3：在楼梯上方 2.2m 处吊一根横梁 -> 抓出 stair_headroom
    {
        BuildingInstance bad = base;
        Box3 beam = bBox(bad, CORR_W + 0.3f, 3.2f, bad.lw - 0.3f, 3.6f, INTERIOR_FLOOR_Y0 + 2.2f, INTERIOR_FLOOR_Y0 + 2.5f);
        bad.blockers.push_back(beam);
        bad.interiorBoxes.push_back(ColoredBox{beam, 0.5f, 0.5f, 0.5f, 1.0f});
        const auto issues = auditBuildingStructure(bad);
        bool hit = false;
        for (const auto& is : issues) if (is.kind == "stair_headroom") hit = true;
        CHECK_TRUE(hit);
    }
}


namespace {
    bool walkWithBoxes(const BuildingInstance& b, WalkerState& w, float lx, float lz,
                       const std::vector<Box3>& blockers, float speed = 3.2f, float timeoutSec = 14.0f, float tol = 0.22f) {
        float tx, tz;
        b.localToWorld(lx, lz, tx, tz);
        const int maxSteps = static_cast<int>(timeoutSec * 60.0f);
        for (int i = 0; i < maxSteps; ++i) {
            const float dx = tx - w.x, dz = tz - w.z;
            const float d = std::sqrt(dx * dx + dz * dz);
            if (d < tol) return true;
            const float sp = std::min(speed, d * 4.5f);
            WalkerInput in;
            in.velX = dx / d * sp;
            in.velZ = dz / d * sp;
            stepWalker(w, in, 1.0 / 60.0, b.supportBoxes, b.ramps, blockers, groundHeightAtCity(w.x, w.z));
            g_visualPenFrames += countVisualPenetration(b, w);
        }
        return false;
    }

    Box3 groupLocalBoxRelPivot(const city::PrefabDef& def, const std::string& groupId, Vec3f& pivOut) {
        const city::PrefabPart* first = nullptr;
        for (const auto& p : def.parts) if (p.id == groupId) { first = &p; break; }
        Box3 b{1e9f, 1e9f, 1e9f, -1e9f, -1e9f, -1e9f};
        if (first) {
            pivOut = first->effectivePivot();
            for (const auto& p : def.parts) {
                if (p.id != groupId) continue;
                const float ox = p.center.x - pivOut.x, oy = p.center.y - pivOut.y, oz = p.center.z - pivOut.z;
                const float hx = p.size.x * 0.5f, hz = p.size.z * 0.5f;
                const float cr = std::fabs(std::cos(p.yawDeg * 3.14159265f / 180.0f));
                const float sr = std::fabs(std::sin(p.yawDeg * 3.14159265f / 180.0f));
                const float ex = hx * cr + hz * sr, ez = hx * sr + hz * cr;
                b.minX = std::min(b.minX, ox - ex); b.maxX = std::max(b.maxX, ox + ex);
                b.minY = std::min(b.minY, oy - p.size.y * 0.5f); b.maxY = std::max(b.maxY, oy + p.size.y * 0.5f);
                b.minZ = std::min(b.minZ, oz - ez); b.maxZ = std::max(b.maxZ, oz + ez);
            }
        }
        return b;
    }

    Box3 doorLeafAABBAt(const city::PlacedPrefab& pp, float angleDeg) {
        Vec3f piv{};
        const Box3 local = groupLocalBoxRelPivot(*pp.def, "leaf", piv);
        float ox, oz;
        city::rotateXZ(piv.x, piv.z, pp.worldYawDeg, ox, oz);
        return city::computeChildLocalBoxWorldAABB(local, pp.worldOriginX + ox, pp.baseY + piv.y, pp.worldOriginZ + oz,
                                                   pp.worldYawDeg + angleDeg);
    }
}

TEST_CASE("city/prefab JSON parser roundtrip and strict prefab validation") {
    gamejson::Value v;
    std::string err;
    CHECK_TRUE(gamejson::Value::parse(R"({"a":[1,true,"中文\u4e2d"],"b":{"k":-2.5}})", v, &err));
    CHECK_NEAR(v.get("b").get("k").asNumber(), -2.5, 1e-6);
    const std::string dumped = v.dump(2);
    gamejson::Value v2;
    CHECK_TRUE(gamejson::Value::parse(dumped, v2, &err));
    CHECK_EQ(v2.get("a").arr.size(), static_cast<size_t>(3));
    CHECK_FALSE(gamejson::Value::parse("{bad json", v, &err));

    city::PrefabLibrary lib;
    lib.loadFromJsonText(R"({"prefabs":{"box_a":{"parts":[{"pos":[0,0.5,0],"size":[1,1,1]}]}}})", "unit");
    CHECK_THROWS_AS(lib.loadFromJsonText(R"({"prefabs":{"box_a":{"parts":[{"pos":[0,0.5,0],"size":[1,1,1]}]}}})", "dup"), std::runtime_error);
    CHECK_THROWS_AS(lib.loadFromJsonText(
        R"({"prefabs":{"bad_target":{"parts":[{"pos":[0,0.5,0],"size":[1,1,1]}],"interact":{"prompt":"x","onUse":[{"type":"rotate","target":"missing"}]}}}})", "bad"), std::runtime_error);
    CHECK_THROWS_AS(city::PrefabScene::parseText(R"({"buildingCenter":[-24,-45.5],"instances":[{"prefab":"not_exists","pos":[0,0,0]}]})", lib), std::runtime_error);
}

TEST_CASE("city/prefab placement audit rejects out-of-room and doorway-blocking furniture") {
    const std::string assetsRoot = std::string(CITYBLOCK_ASSETS_DIR);
    city::PrefabLibrary lib;
    lib.loadFromDirectory(assetsRoot + "/prefabs");

    auto town = generateTestTown();
    BuildingInstance base{};
    bool found = false;
    for (const auto& b : town.buildings) {
        if (std::fabs(b.cx + 24.0f) < 0.05f && std::fabs(b.cz + 45.5f) < 0.05f) { base = b; found = true; break; }
    }
    CHECK_TRUE(found);
    CHECK_TRUE(base.prefabInterior);

    city::PrefabScene badScene;
    badScene.matchCx = base.cx; badScene.matchCz = base.cz;
    city::PrefabPlacement pl;
    pl.prefab = "wardrobe_oak"; pl.floor = 1; pl.room = 0; pl.posMode = "local";
    pl.pos = Vec3f{CORR_W + 0.3f, 0.0f, 11.6f};
    badScene.placements.push_back(pl);
    BuildingInstance copy1 = base;
    CHECK_THROWS_AS(city::applyPrefabSceneToBuilding(copy1, lib, badScene), std::runtime_error);

    pl.pos = Vec3f{2.85f, 0.0f, 9.4f};
    badScene.placements[0] = pl;
    BuildingInstance copy2 = base;
    CHECK_THROWS_AS(city::applyPrefabSceneToBuilding(copy2, lib, badScene), std::runtime_error);
}


TEST_CASE("city/mint house prefab scene builds, doors swing with real colliders, all 20 rooms walkable") {
    const std::string assetsRoot = std::string(CITYBLOCK_ASSETS_DIR);
    city::PrefabLibrary lib;
    lib.loadFromDirectory(assetsRoot + "/prefabs");
    CHECK_TRUE(lib.defs.size() >= 100);
    const city::PrefabScene sc = city::PrefabScene::loadFromFile(assetsRoot + "/scenes/mint_house.json", lib);
    CHECK_EQ(sc.roomTitles.size(), static_cast<size_t>(20));

    auto town = generateTestTown();
    BuildingInstance b{};
    bool found = false;
    for (const auto& item : town.buildings) {
        if (std::fabs(item.cx - sc.matchCx) < 0.05f && std::fabs(item.cz - sc.matchCz) < 0.05f) { b = item; found = true; break; }
    }
    CHECK_TRUE(found);
    std::vector<city::PlacedPrefab> placed = city::applyPrefabSceneToBuilding(b, lib, sc);
    CHECK_TRUE(placed.size() >= 250);
    const auto sparkStrip = std::find_if(placed.begin(), placed.end(), [](const city::PlacedPrefab& p) {
        return p.instanceId == "mint_entry_sparking_power_strip";
    });
    CHECK_TRUE(sparkStrip != placed.end());
    if (sparkStrip != placed.end()) {
        CHECK_EQ(sparkStrip->prefabName, std::string("power_strip_sparking"));
        CHECK_EQ(sparkStrip->floor, 1);
        CHECK_EQ(sparkStrip->roomIndex, -1); // 正门内侧公共走廊
        CHECK_TRUE(sparkStrip->solidBoxes.empty()); // 小插排不挡走廊
        CHECK_TRUE(sparkStrip->def->parts.size() >= 10);
        CHECK_EQ(sparkStrip->def->lights.size(), static_cast<size_t>(1));
    }
    CHECK_EQ(auditBuildingStructure(b).size(), static_cast<size_t>(0));

    std::vector<Box3> openDoorBoxes;
    int doorCount = 0;
    auto distXZ = [](const Box3& bx, float x, float z) {
        const float dx = std::max({bx.minX - x, 0.0f, x - bx.maxX});
        const float dz = std::max({bx.minZ - z, 0.0f, z - bx.maxZ});
        return std::sqrt(dx * dx + dz * dz);
    };
    for (size_t i = 0; i < sc.placements.size(); ++i) {
        const auto& pp = placed[i];
        if (pp.prefabName != "door_interior") continue;
        ++doorCount;
        const float angleOn = sc.placements[i].hasAngleOn ? sc.placements[i].angleOnOverride : pp.interact.effects.front().angleOn;
        Box3 closedBox = doorLeafAABBAt(pp, 0.0f);
        Box3 openBox = doorLeafAABBAt(pp, angleOn);
        openDoorBoxes.push_back(openBox);
        float fx, fz;
        city::rotateXZ(0.625f, 0.0f, sc.placements[i].yawDeg, fx, fz);
        float dwx, dwz;
        b.localToWorld(sc.placements[i].pos.x + fx, sc.placements[i].pos.z + fz, dwx, dwz);
        CHECK_TRUE(distXZ(closedBox, dwx, dwz) < 0.05f);                 // 关门挡门洞中心
        CHECK_TRUE(distXZ(openBox, dwx, dwz) >= WALKER_RADIUS - 0.01f);   // 开门后中心让出角色半径
    }
    CHECK_EQ(doorCount, 24);

    std::vector<Box3> allBlockers = b.blockers;
    allBlockers.insert(allBlockers.end(), openDoorBoxes.begin(), openDoorBoxes.end());

    g_visualPenFrames = 0;
    WalkerState w = makeWalkerAtLocal(b, CORR_W * 0.5f, b.id - 1.5f, INTERIOR_FLOOR_Y0);
    const float laneAx = laneACenterX(b), laneBx = laneBCenterX(b);
    const float zTopMid = STAIR_LAND_N - 0.5f;
    const float stairDoorZ = STAIR_SD - STAIR_LAND_S * 0.5f;

    for (int m = 0; m < b.floors; ++m) {
        const float fy = INTERIOR_FLOOR_Y0 + m * FLOOR_H;
        CHECK_TRUE(walkWithBoxes(b, w, CORR_W * 0.5f, 1.0f, allBlockers));
        CHECK_TRUE(walkWithBoxes(b, w, CORR_W * 0.5f, b.id - 1.0f, allBlockers));
        CHECK_TRUE(walkWithBoxes(b, w, CORR_W * 0.5f, 11.6f, allBlockers));

        // L0 -> R1 -> R0
        const float zcL0 = (b.roomsLocal[0].z0 + b.roomsLocal[0].z1) * 0.5f;
        const float cxL0 = (b.roomsLocal[0].x0 + b.roomsLocal[0].x1) * 0.5f;
        CHECK_TRUE(walkWithBoxes(b, w, CORR_W * 0.5f, zcL0, allBlockers));
        CHECK_TRUE(walkWithBoxes(b, w, cxL0, zcL0, allBlockers, 3.0f, 14.0f, 0.3f));
        CHECK_NEAR(w.y, fy, 0.15f);

        const float cxR1 = (b.roomsLocal[3].x0 + b.roomsLocal[3].x1) * 0.5f;
        CHECK_TRUE(walkWithBoxes(b, w, cxR1, zcL0, allBlockers, 3.0f, 16.0f, 0.3f));
        CHECK_NEAR(w.y, fy, 0.15f);

        const float cxR0 = (b.roomsLocal[2].x0 + b.roomsLocal[2].x1) * 0.5f;
        const float czR0 = (b.roomsLocal[2].z0 + b.roomsLocal[2].z1) * 0.5f;
        CHECK_TRUE(walkWithBoxes(b, w, cxR0, b.roomsLocal[3].z0 + 0.95f, allBlockers));
        CHECK_TRUE(walkWithBoxes(b, w, cxR0, czR0, allBlockers, 3.0f, 14.0f, 0.3f));
        CHECK_NEAR(w.y, fy, 0.15f);

        CHECK_TRUE(walkWithBoxes(b, w, cxR1, zcL0, allBlockers, 3.0f, 16.0f, 0.3f));
        CHECK_TRUE(walkWithBoxes(b, w, CORR_W * 0.5f, zcL0, allBlockers, 3.0f, 16.0f, 0.3f));

        // L1 -> R2
        const float zcL1 = (b.roomsLocal[1].z0 + b.roomsLocal[1].z1) * 0.5f;
        const float cxL1 = (b.roomsLocal[1].x0 + b.roomsLocal[1].x1) * 0.5f;
        CHECK_TRUE(walkWithBoxes(b, w, CORR_W * 0.5f, zcL1, allBlockers));
        CHECK_TRUE(walkWithBoxes(b, w, cxL1, zcL1, allBlockers, 3.0f, 14.0f, 0.3f));
        CHECK_NEAR(w.y, fy, 0.15f);
        const float cxR2 = (b.roomsLocal[4].x0 + b.roomsLocal[4].x1) * 0.5f;
        CHECK_TRUE(walkWithBoxes(b, w, cxR2, zcL1, allBlockers, 3.0f, 14.0f, 0.3f));
        CHECK_NEAR(w.y, fy, 0.15f);

        CHECK_TRUE(walkWithBoxes(b, w, CORR_W * 0.5f, zcL1, allBlockers, 3.0f, 16.0f, 0.3f));
        CHECK_TRUE(walkWithBoxes(b, w, CORR_W * 0.5f, stairDoorZ, allBlockers));
        CHECK_NEAR(w.y, fy, 0.2f);

        if (m + 1 < b.floors) {
            CHECK_TRUE(walkWithBoxes(b, w, CORR_W + 0.85f, stairDoorZ, allBlockers));
            CHECK_TRUE(walkWithBoxes(b, w, laneAx, stairDoorZ, allBlockers));
            CHECK_TRUE(walkWithBoxes(b, w, laneAx, zTopMid, allBlockers));
            CHECK_TRUE(walkWithBoxes(b, w, laneBx, zTopMid, allBlockers));
            CHECK_TRUE(walkWithBoxes(b, w, laneBx, STAIR_SD - 1.0f, allBlockers));
            CHECK_NEAR(w.y, fy + FLOOR_H, 0.25f);
            CHECK_TRUE(walkWithBoxes(b, w, CORR_W + 0.85f, stairDoorZ, allBlockers));
            CHECK_TRUE(walkWithBoxes(b, w, CORR_W * 0.5f, stairDoorZ, allBlockers));
            CHECK_NEAR(w.y, fy + FLOOR_H, 0.2f);
        }
    }
    CHECK_EQ(g_visualPenFrames, 0);
}


TEST_CASE("city/prefab interact focus sits on part bbox center (door leaf center instead of hinge)") {
    const std::string assetsRoot = std::string(CITYBLOCK_ASSETS_DIR);
    city::PrefabLibrary lib;
    lib.loadFromDirectory(assetsRoot + "/prefabs");
    const city::PrefabScene sc = city::PrefabScene::loadFromFile(assetsRoot + "/scenes/mint_house.json", lib);
    auto town = generateTestTown();
    BuildingInstance b{};
    for (const auto& item : town.buildings) {
        if (std::fabs(item.cx - sc.matchCx) < 0.05f && std::fabs(item.cz - sc.matchCz) < 0.05f) { b = item; break; }
    }
    std::vector<city::PlacedPrefab> placed = city::applyPrefabSceneToBuilding(b, lib, sc);
    int checked = 0;
    for (size_t i = 0; i < sc.placements.size(); ++i) {
        if (placed[i].prefabName != "door_interior") continue;
        ++checked;
        const auto& pl = sc.placements[i];
        const auto& pp = placed[i];
        float ox = 0.0f, oz = 0.0f;
        city::rotateXZ(0.59f, 0.0f, pl.yawDeg, ox, oz); // 门扇中心在规范局部 +X 0.59m 处
        const float expLx = pp.localOriginX + ox;
        const float expLz = pp.localOriginZ + oz;
        float flx = 0.0f, flz = 0.0f;
        b.worldToLocal(pp.worldFocusX, pp.worldFocusZ, flx, flz);
        CHECK_NEAR(flx, expLx, 0.08f);
        CHECK_NEAR(flz, expLz, 0.08f);
        const float focusFromHinge = std::sqrt((pp.worldFocusX - pp.worldOriginX) * (pp.worldFocusX - pp.worldOriginX) +
                                               (pp.worldFocusZ - pp.worldOriginZ) * (pp.worldFocusZ - pp.worldOriginZ));
        CHECK_TRUE(focusFromHinge > 0.45f);
    }
    CHECK_EQ(checked, 24);
}

TEST_CASE("city/terrain generation is deterministic per seed and differs across seeds") {
    using namespace city::terrain;
    TerrainParams p = TerrainParams::makeDefault();
    p.worldSize = 1536.0f; p.cellSize = 8.0f; // 小画布单测快
    TerrainMap a = generateTerrain(p);
    TerrainMap b = generateTerrain(p);
    CHECK_EQ(a.cols, b.cols);
    CHECK_EQ(a.rows, b.rows);
    bool identical = true;
    for (size_t i = 0; i < a.heights.size(); ++i) if (a.heights[i] != b.heights[i]) identical = false;
    CHECK_TRUE(identical);

    TerrainParams p2 = p; p2.seed += 1;
    TerrainMap c = generateTerrain(p2);
    int diffCount = 0;
    for (size_t i = 0; i < a.heights.size(); ++i) if (std::abs(a.heights[i] - c.heights[i]) > 1e-4f) ++diffCount;
    CHECK_TRUE(diffCount > static_cast<int>(a.heights.size() / 10));
}

TEST_CASE("city/terrain river carves below water level along control points and banks rise") {
    using namespace city::terrain;
    TerrainParams p = TerrainParams::makeDefault(); // 全尺寸画布，保证控制点都在界内
    TerrainMap m = generateTerrain(p);
    // Catmull-Rom 样条严格经过每个控制点（非端点内部控制点 t=0 处精确等于控制点坐标）
    const size_t n = p.mainRiverControlPoints.size();
    int belowWaterHits = 0, bankRiseHits = 0;
    for (size_t i = 1; i + 1 < n; ++i) {
        const auto cp = p.mainRiverControlPoints[i];
        const float hCenter = m.heightAt(cp.x, cp.z);
        // 沿 X 向两侧 ±40m 的岸顶高度应明显高于水面（法向粗略近似即可满足 >1.8m 判据）
        const float hLeft = m.heightAt(cp.x - 40.0f, cp.z);
        const float hRight = m.heightAt(cp.x + 40.0f, cp.z);
        if (hCenter < p.waterLevel - 0.5f) ++belowWaterHits;
        if (std::max(hLeft, hRight) > p.waterLevel + 1.8f) ++bankRiseHits;
    }
    CHECK_TRUE(belowWaterHits >= 4);
    CHECK_TRUE(bankRiseHits >= 4);
    CHECK_TRUE(m.heightAt(1e7f, 1e7f) > -100.0f); // 界外钳制不崩
}

TEST_CASE("city/terrain land classes separate water flat valley and steep slopes sanely") {
    using namespace city::terrain;
    TerrainParams p = TerrainParams::makeDefault();
    p.worldSize = 3072.0f; p.cellSize = 6.0f;
    TerrainMap m = generateTerrain(p);
    CHECK_EQ(static_cast<int>(m.classes.size()), m.cols * m.rows);
    size_t flat = 0, water = 0;
    for (size_t i = 0; i < m.classes.size(); ++i) {
        if (m.classes[i] == LandClass::FlatBuildable) {
            ++flat;
            CHECK_TRUE(m.slopeDeg[i] < 4.5f);
            CHECK_TRUE(m.heights[i] >= m.params.waterLevel + 1.6f);
        }
        if (m.classes[i] == LandClass::Water) ++water;
    }
    CHECK_TRUE(flat > m.classes.size() / 20); // 河谷冲积平原必须留出成片宜建地
    CHECK_TRUE(water > 100);
    CHECK_TRUE(m.recommendedSite.meanBuildability > 0.5f);
    CHECK_TRUE(m.buildabilityAt(m.recommendedSite.centerX, m.recommendedSite.centerZ) > 0.2f);
}

TEST_CASE("city/terrain survey PNG writer outputs valid signature and non-trivial file") {
    using namespace city::terrain;
    TerrainParams p = TerrainParams::makeDefault();
    p.worldSize = 1024.0f; p.cellSize = 8.0f;
    TerrainMap m = generateTerrain(p);
    SurveyImage img = renderTerrainSurvey(m, 256, SurveyMode::Composite);
    CHECK_EQ(img.width, 256);
    const std::string path = "test_terrain_survey_out.png";
    std::remove(path.c_str());
    saveSurveyPng(path, img);
    FILE* f = std::fopen(path.c_str(), "rb");
    CHECK_TRUE(f != nullptr);
    if (f) {
        unsigned char header[8] = {0};
        size_t n = std::fread(header, 1, 8, f);
        std::fseek(f, 0, SEEK_END);
        const long sz = std::ftell(f);
        std::fclose(f);
        CHECK_EQ(n, size_t(8));
        const unsigned char sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
        bool sigOk = true;
        for (int i = 0; i < 8; ++i) if (header[i] != sig[i]) sigOk = false;
        CHECK_TRUE(sigOk);
        CHECK_TRUE(sz > 256 * 256 * 3); // 含完整 RGB 数据
    }
    std::remove(path.c_str());
}


TEST_CASE("city/vegetation deterministic ecological scatter stays out of water and respects tree line") {
    using namespace city::terrain;
    TerrainParams tp = TerrainParams::makeDefault();
    tp.worldSize = 2048.0f;
    tp.cellSize = 12.0f;
    TerrainMap map = generateTerrain(tp);
    VegetationParams vp = VegetationParams::makeDefault();
    vp.spacing = 14.0f;
    VegetationField a = generateVegetation(map, vp);
    VegetationField b = generateVegetation(map, vp);

    CHECK_EQ(a.points.size(), b.points.size());
    CHECK_TRUE(a.points.size() > 100);
    CHECK_TRUE(a.counts[0] > 0);
    CHECK_TRUE(a.counts[1] > 0);
    CHECK_TRUE(a.counts[2] > 0);
    CHECK_TRUE(a.counts[3] > 0);
    CHECK_EQ(a.counts[0] + a.counts[1] + a.counts[2] + a.counts[3], a.points.size());
    for (size_t i = 0; i < a.points.size(); ++i) {
        const auto& p = a.points[i];
        const auto& q = b.points[i];
        CHECK_EQ(p.x, q.x);
        CHECK_EQ(p.y, q.y);
        CHECK_EQ(p.z, q.z);
        CHECK_EQ(p.scale, q.scale);
        CHECK_TRUE(p.kind == q.kind);
        CHECK_TRUE(p.y >= map.params.waterLevel + 0.42f);
        CHECK_TRUE(p.scale > 0.0f);
        if (p.kind == VegetationKind::Broadleaf || p.kind == VegetationKind::Pine) {
            CHECK_TRUE(p.y < map.params.waterLevel + vp.treeLine);
        }
    }
    VegetationParams none = vp;
    none.density = 0.0f;
    CHECK_TRUE(generateVegetation(map, none).points.empty());
}


TEST_CASE("city/village plan has ten road-facing homes and clears only settlement footprints") {
    using namespace city::terrain;
    using namespace city::village;
    TerrainParams tp = TerrainParams::makeDefault();
    tp.worldSize = 2048.0f;
    tp.cellSize = 12.0f;
    TerrainMap map = generateTerrain(tp);
    VillagePlan plan = generateVillagePlan(map);
    VillagePlan same = generateVillagePlan(map);
    CHECK_EQ(plan.houses.size(), size_t(10));
    CHECK_EQ(plan.roads.size(), size_t(96));
    CHECK_EQ(plan.fields.size(), size_t(2));
    CHECK_TRUE(map.riverDistanceFastAt(plan.bridgeX, plan.bridgeZ) < 12.0f);
    CHECK_TRUE(plan.clearsVegetationAt(plan.bridgeX, plan.bridgeZ));
    CHECK_FALSE(plan.clearsVegetationAt(plan.centerX + 900.0f, plan.centerZ + 900.0f));

    for (size_t i = 0; i < plan.houses.size(); ++i) {
        const auto& h = plan.houses[i];
        CHECK_EQ(h.x, same.houses[i].x);
        CHECK_EQ(h.y, same.houses[i].y);
        CHECK_EQ(h.z, same.houses[i].z);
        CHECK_TRUE(h.y > map.params.waterLevel);
        CHECK_TRUE(std::abs(h.roadX - h.x) > 20.0f); // 房屋与道路之间留出门前空间
        CHECK_TRUE(plan.clearsVegetationAt(h.x, h.z));
    }
    const auto& road = plan.roads.front();
    CHECK_TRUE(plan.clearsVegetationAt((road.x0 + road.x1) * 0.5f, (road.z0 + road.z1) * 0.5f));

    VegetationParams vp = VegetationParams::makeDefault();
    vp.spacing = 20.0f;
    VegetationField vegetation = generateVegetation(map, vp);
    const size_t before = vegetation.points.size();
    clearVillageVegetation(plan, vegetation);
    CHECK_TRUE(vegetation.points.size() < before);
    CHECK_EQ(vegetation.counts[0] + vegetation.counts[1] + vegetation.counts[2] + vegetation.counts[3], vegetation.points.size());
    for (const auto& p : vegetation.points) CHECK_FALSE(plan.clearsVegetationAt(p.x, p.z));
}


TEST_CASE("city/history market evolution preserves village identity and frozen JSON roundtrip") {
    using namespace city::terrain;
    using namespace city::village;
    TerrainParams tp = TerrainParams::makeDefault();
    tp.worldSize = 2048.0f;
    tp.cellSize = 12.0f;
    TerrainMap map = generateTerrain(tp);
    VillagePlan village = generateVillagePlan(map);
    VillagePlan town = generateMarketTownPlan(village, map);
    CHECK_EQ(town.stage, 2);
    CHECK_EQ(town.houses.size(), size_t(18));
    CHECK_EQ(town.fields.size(), size_t(2));
    CHECK_EQ(town.marketStalls.size(), size_t(4));
    CHECK_TRUE(town.historyEvents.size() > village.historyEvents.size());
    CHECK_EQ(town.houses[2].usage, "杂货铺");
    CHECK_EQ(town.houses[6].usage, "木工坊");
    for (size_t i = 0; i < village.houses.size(); ++i) {
        CHECK_EQ(town.houses[i].id, village.houses[i].id);
        CHECK_EQ(town.houses[i].x, village.houses[i].x);
        CHECK_EQ(town.houses[i].y, village.houses[i].y);
        CHECK_EQ(town.houses[i].z, village.houses[i].z);
        CHECK_EQ(town.houses[i].builtStage, 1);
    }
    CHECK_TRUE(town.houses[10].builtStage == 2);
    CHECK_TRUE(town.fields[0].x != village.fields[0].x);
    bool sawGravel = false, sawDirt = false;
    for (const auto& r : town.roads) {
        if (r.surface == RoadSurface::Gravel) sawGravel = true;
        if (r.surface == RoadSurface::Dirt) sawDirt = true;
    }
    CHECK_TRUE(sawGravel);
    CHECK_TRUE(sawDirt);

    gamejson::Value encoded = villagePlanToJson(town);
    gamejson::Value decodedJson;
    std::string error;
    CHECK_TRUE(gamejson::Value::parse(encoded.dump(2), decodedJson, &error));
    VillagePlan decoded = villagePlanFromJson(decodedJson);
    CHECK_EQ(decoded.stageName, town.stageName);
    CHECK_EQ(decoded.houses.size(), town.houses.size());
    CHECK_EQ(decoded.roads.size(), town.roads.size());
    CHECK_EQ(decoded.fields.size(), town.fields.size());
    CHECK_EQ(decoded.marketStalls.size(), town.marketStalls.size());
    CHECK_EQ(decoded.historyEvents.size(), town.historyEvents.size());
    for (size_t i = 0; i < town.houses.size(); ++i) {
        CHECK_EQ(decoded.houses[i].id, town.houses[i].id);
        CHECK_EQ(decoded.houses[i].x, town.houses[i].x);
        CHECK_EQ(decoded.houses[i].usage, town.houses[i].usage);
    }

    const std::string dir = "test_settlement_history";
    std::filesystem::remove_all(dir);
    VillagePlan city = generateRiverCityPlan(town, map);
    exportSettlementHistory(dir, map, village, town, city);
    CHECK_TRUE(std::filesystem::file_size(dir + "/stage_0_natural.json") > 100);
    VillagePlan loadedVillage = loadVillagePlanJson(dir + "/stage_1_village.json");
    VillagePlan loadedTown = loadVillagePlanJson(dir + "/stage_2_market_town.json");
    VillagePlan loadedCity = loadVillagePlanJson(dir + "/stage_3_river_city.json");
    CHECK_EQ(loadedVillage.houses.size(), size_t(10));
    CHECK_EQ(loadedTown.houses.size(), size_t(18));
    CHECK_EQ(loadedCity.houses.size(), size_t(200));
    CHECK_EQ(loadedCity.roads.size(), size_t(456));
    CHECK_EQ(loadedCity.marketStalls.size(), size_t(28));
    CHECK_TRUE(loadedCity.bridgeKind == BridgeKind::Wood);
    CHECK_EQ(loadedCity.bridgeId, "bridge_1");
    CHECK_EQ(loadedCity.additionalBridges.size(), size_t(1));
    CHECK_TRUE(loadedCity.additionalBridges[0].kind == BridgeKind::Stone);
    CHECK_EQ(loadedCity.additionalBridges[0].id, "bridge_2");
    CHECK_THROWS_AS(loadVillagePlanJson(dir + "/missing.json"), std::runtime_error);
    std::filesystem::remove_all(dir);
}

TEST_CASE("city/market town grows to two hundred households on a connected street grid") {
    using namespace city::terrain;
    using namespace city::village;
    TerrainParams tp = TerrainParams::makeDefault();
    tp.worldSize = 2048.0f;
    tp.cellSize = 12.0f;
    TerrainMap map = generateTerrain(tp);
    VillagePlan village = generateVillagePlan(map);
    VillagePlan town = generateMarketTownPlan(village, map);
    VillagePlan city = generateRiverCityPlan(town, map);
    VillagePlan sameCity = generateRiverCityPlan(town, map);

    CHECK_EQ(city.stage, 3);
    CHECK_EQ(city.stageName, "双岸集市镇");
    CHECK_EQ(city.houses.size(), size_t(200));
    CHECK_EQ(city.roads.size(), size_t(456)); // 96 老街 + 80 外环 + 16 横路 + 8 新桥引道 + 256 第二圈网格道路
    CHECK_EQ(city.fields.size(), size_t(2));
    CHECK_TRUE(city.bridgeKind == BridgeKind::Wood);
    CHECK_EQ(city.bridgeId, "bridge_1");
    CHECK_NEAR(city.bridgeWidth, 7.0f, 1e-5f);
    CHECK_EQ(city.additionalBridges.size(), size_t(1));
    const BridgeLot& stoneBridge = city.additionalBridges[0];
    CHECK_TRUE(stoneBridge.kind == BridgeKind::Stone);
    CHECK_EQ(stoneBridge.id, "bridge_2");
    CHECK_NEAR(stoneBridge.width, 9.5f, 1e-5f);
    CHECK_NEAR(stoneBridge.archRise, 3.2f, 1e-5f);
    CHECK_TRUE(stoneBridge.z != city.bridgeZ);
    CHECK_TRUE(city.clearsVegetationAt(stoneBridge.x, stoneBridge.z));
    CHECK_EQ(city.clearanceZones.size(), size_t(2));
    CHECK_EQ(city.clearanceZones[0].id, "urban_clear_west");
    CHECK_EQ(city.clearanceZones[1].id, "urban_clear_east");
    CHECK_TRUE(city.clearsVegetationAt(city.bridgeX - 300.0f, city.centerZ));
    CHECK_TRUE(city.clearsVegetationAt(city.bridgeX + 300.0f, city.centerZ));
    CHECK_FALSE(city.clearsVegetationAt(city.bridgeX + 700.0f, city.centerZ + 500.0f));
    CHECK_EQ(sameCity.houses.size(), city.houses.size());
    CHECK_EQ(sameCity.roads.size(), city.roads.size());

    for (size_t i = 0; i < town.houses.size(); ++i) {
        CHECK_EQ(city.houses[i].id, town.houses[i].id);
        CHECK_EQ(city.houses[i].x, town.houses[i].x);
        CHECK_EQ(city.houses[i].y, town.houses[i].y);
        CHECK_EQ(city.houses[i].z, town.houses[i].z);
        CHECK_EQ(city.houses[i].builtStage, town.houses[i].builtStage);
        CHECK_EQ(city.houses[i].usage, town.houses[i].usage);
    }
    for (size_t i = 0; i < town.roads.size(); ++i) {
        CHECK_EQ(city.roads[i].id, town.roads[i].id);
        CHECK_EQ(city.roads[i].x0, town.roads[i].x0);
        CHECK_EQ(city.roads[i].z0, town.roads[i].z0);
    }
    const std::array<const char*, 6> commercialUsages{"布庄", "客栈", "餐馆", "货行", "纸笔铺", "仓库"};
    for (const char* usage : commercialUsages) {
        const auto it = std::find_if(city.houses.begin() + 18, city.houses.end(),
                                     [&](const HouseLot& h) { return h.usage == usage; });
        CHECK_TRUE(it != city.houses.end());
    }
    for (const auto& h : city.houses) {
        CHECK_TRUE(h.usage != "学校");
        CHECK_TRUE(h.usage != "邮局");
        CHECK_TRUE(h.usage != "书店");
    }
    for (size_t i = 0; i < city.houses.size(); ++i) {
        CHECK_EQ(sameCity.houses[i].id, city.houses[i].id);
        CHECK_EQ(sameCity.houses[i].x, city.houses[i].x);
        CHECK_EQ(sameCity.houses[i].y, city.houses[i].y);
        CHECK_EQ(sameCity.houses[i].z, city.houses[i].z);
        CHECK_EQ(sameCity.houses[i].roadX, city.houses[i].roadX);
        CHECK_EQ(sameCity.houses[i].yawDeg, city.houses[i].yawDeg);
    }
    for (size_t i = 18; i < city.houses.size(); ++i) {
        CHECK_EQ(city.houses[i].builtStage, 3);
        CHECK_EQ(city.houses[i].id, "house_" + std::to_string(i + 1));
        CHECK_TRUE(city.clearsVegetationAt(city.houses[i].x, city.houses[i].z));
        CHECK_TRUE(city.clearsVegetationAt(city.houses[i].roadX, city.houses[i].roadZ));
    }
    CHECK_EQ(town.marketStalls.size(), size_t(4));
    CHECK_EQ(city.marketStalls.size(), size_t(28));
    std::set<std::string> marketGoods;
    for (size_t i = 0; i < city.marketStalls.size(); ++i) {
        const auto& stall = city.marketStalls[i];
        CHECK_EQ(stall.id, "stall_" + std::to_string(i + 1));
        CHECK_TRUE(city.clearsVegetationAt(stall.x, stall.z));
        marketGoods.insert(stall.goods);
        if (i < town.marketStalls.size()) {
            CHECK_EQ(stall.id, town.marketStalls[i].id);
            CHECK_EQ(stall.x, town.marketStalls[i].x);
            CHECK_EQ(stall.z, town.marketStalls[i].z);
            CHECK_EQ(stall.goods, town.marketStalls[i].goods);
        }
    }
    CHECK_TRUE(marketGoods.size() >= 7);
    CHECK_TRUE(city.fields[0].x < town.fields[0].x);
    CHECK_TRUE(city.fields[1].x > town.fields[1].x);
    CHECK_EQ(city.fields[0].id, town.fields[0].id);
    CHECK_EQ(city.fields[1].id, town.fields[1].id);

    int pavedCount = 0, dirtCount = 0, gravelCount = 0;
    for (const auto& r : city.roads) {
        if (r.surface == RoadSurface::Paved) ++pavedCount;
        if (r.surface == RoadSurface::Dirt) ++dirtCount;
        if (r.surface == RoadSurface::Gravel) ++gravelCount;
    }
    CHECK_EQ(pavedCount, 440);
    CHECK_EQ(dirtCount, 16); // 主街中心 480m 铺装，最外两端仍未铺装；新桥引道全部铺装
    CHECK_EQ(gravelCount, 0);

    gamejson::Value encoded = villagePlanToJson(city), decodedJson;
    std::string error;
    CHECK_TRUE(gamejson::Value::parse(encoded.dump(2), decodedJson, &error));
    VillagePlan decoded = villagePlanFromJson(decodedJson);
    CHECK_EQ(decoded.stage, city.stage);
    CHECK_EQ(decoded.houses.size(), city.houses.size());
    CHECK_EQ(decoded.roads.size(), city.roads.size());
    CHECK_EQ(decoded.marketStalls.size(), city.marketStalls.size());
    CHECK_EQ(decoded.clearanceZones.size(), city.clearanceZones.size());
    CHECK_EQ(decoded.historyEvents.size(), city.historyEvents.size());
    CHECK_TRUE(decoded.bridgeKind == BridgeKind::Wood);
    CHECK_EQ(decoded.bridgeId, city.bridgeId);
    CHECK_NEAR(decoded.bridgeWidth, city.bridgeWidth, 1e-5f);
    CHECK_EQ(decoded.additionalBridges.size(), size_t(1));
    CHECK_TRUE(decoded.additionalBridges[0].kind == BridgeKind::Stone);
    CHECK_EQ(decoded.additionalBridges[0].id, "bridge_2");
    CHECK_NEAR(decoded.additionalBridges[0].archRise, stoneBridge.archRise, 1e-5f);
    CHECK_EQ(decoded.additionalBridges[0].x, stoneBridge.x);
    CHECK_EQ(decoded.additionalBridges[0].z, stoneBridge.z);
    for (size_t i = 18; i < decoded.houses.size(); ++i) {
        CHECK_EQ(decoded.houses[i].id, city.houses[i].id);
        CHECK_EQ(decoded.houses[i].usage, city.houses[i].usage);
        CHECK_EQ(decoded.houses[i].builtStage, 3);
    }
    for (size_t i = 0; i < decoded.marketStalls.size(); ++i) {
        CHECK_EQ(decoded.marketStalls[i].id, city.marketStalls[i].id);
        CHECK_EQ(decoded.marketStalls[i].goods, city.marketStalls[i].goods);
        CHECK_EQ(decoded.marketStalls[i].x, city.marketStalls[i].x);
        CHECK_EQ(decoded.marketStalls[i].z, city.marketStalls[i].z);
    }
}
