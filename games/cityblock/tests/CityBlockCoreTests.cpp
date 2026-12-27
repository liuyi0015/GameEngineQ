#include "TestFramework.h"

#include <cmath>
#include <cstdio>
#include <set>
#include <vector>

#include "CityRules.h"
#include "CityWorldGen.h"
#include "TownPlan.h"
#include "WalkPhysics.h"

using namespace city;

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

TEST_CASE("city/walker climbs double-return stairs from floor 0 to top floor and enters every room") {
    for (int rot = 0; rot < 4; ++rot) {
        const BuildingInstance b = generateBuilding(makeTestSpec(rot % 2 == 0 ? 23.0f : 16.0f,
                                                                 rot < 2 ? 25.0f : 20.0f,
                                                                 rot, 3 + (rot % 3), 5000u + static_cast<uint32_t>(rot)));
        const float sw = b.lw - CORR_W;
        const float laneAx = CORR_W + sw * 0.255f;
        const float laneBx = CORR_W + sw * 0.745f;
        const float stairDoorZ = STAIR_SD - STAIR_LAND_S * 0.5f;
        const float zTopMid = STAIR_LAND_N - 0.35f; // 北侧中间平台内部 (z = 1.45)

        WalkerState w = makeWalkerAtLocal(b, CORR_W * 0.5f, b.id - 1.5f, INTERIOR_FLOOR_Y0);
        for (int m = 0; m < b.floors - 1; ++m) {
            const float expectMidY = INTERIOR_FLOOR_Y0 + m * FLOOR_H + FLOOR_H * 0.5f;
            const float expectNextY = INTERIOR_FLOOR_Y0 + (m + 1) * FLOOR_H;
            CHECK_TRUE(walkToLocal(b, w, CORR_W * 0.5f, stairDoorZ));
            CHECK_TRUE(walkToLocal(b, w, CORR_W + 0.85f, stairDoorZ)); // 穿楼梯门进南平台
            CHECK_TRUE(walkToLocal(b, w, laneAx, stairDoorZ));          // 对准 A 跑中线
            CHECK_TRUE(walkToLocal(b, w, laneAx, zTopMid));             // 上 A 跑到北平台
            CHECK_NEAR(w.y, expectMidY, 0.12f);
            CHECK_TRUE(walkToLocal(b, w, laneBx, zTopMid));             // 横穿北平台到 B 跑口
            CHECK_TRUE(walkToLocal(b, w, laneBx, STAIR_SD - 1.0f));     // 上 B 跑到上层南平台
            CHECK_TRUE(walkToLocal(b, w, CORR_W + 0.85f, stairDoorZ));
            CHECK_TRUE(walkToLocal(b, w, CORR_W * 0.5f, stairDoorZ));   // 出楼梯门进上层走廊
            CHECK_NEAR(w.y, expectNextY, 0.08f);
            CHECK_TRUE(w.grounded);
        }

        // 在一楼与顶层分别验证：从走廊出发，真实穿过门洞走进每一间房间
        const int k = leftRowCount(b);
        const int roomCount = static_cast<int>(b.roomsLocal.size());
        CHECK_EQ(roomCount, 2 * k + 1);
        for (int storey : {0, b.floors - 1}) {
            const float storeyY = INTERIOR_FLOOR_Y0 + storey * FLOOR_H;
            for (int ri = 0; ri < roomCount; ++ri) {
                WalkerState wr = makeWalkerAtLocal(b, CORR_W * 0.5f, STAIR_SD + 2.5f, storeyY);
                const auto path = localPathToRoomFromCorridor(b, ri);
                CHECK_TRUE(!path.empty());
                CHECK_TRUE(walkToLocal(b, wr, path[0].x, path[0].z));
                std::vector<Vec2> rest(path.begin() + 1, path.end());
                CHECK_TRUE(walkLocalPath(b, wr, rest));
            }
        }
    }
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
    const CuratedTownPlan a = generateCuratedTown();
    const CuratedTownPlan b = generateCuratedTown();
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
        CHECK_TRUE(fp.minX > -229.0f && fp.maxX < 229.0f && fp.minZ > -229.0f && fp.maxZ < 229.0f);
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
        CHECK_TRUE(std::fabs(wp.x) < 225.0f && std::fabs(wp.z) < 225.0f);
        CHECK_TRUE(groundHeightAtCity(wp.x, wp.z) == ROAD_Y);
    }
}

TEST_CASE("city/curated high-rise 8F and mixed styles keep stairs and rooms walkable") {
    CuratedTownPlan plan = generateCuratedTown();
    int tested = 0;
    bool testedEight = false;
    std::set<int> testedStyles;
    for (const auto& b : plan.buildings) {
        const bool need = (b.floors >= 8 && !testedEight) ||
                          (b.facadeStyle != FacadeStyle::Standard && !testedStyles.contains(static_cast<int>(b.facadeStyle)));
        if (!need) continue;
        if (b.floors >= 8) testedEight = true;
        testedStyles.insert(static_cast<int>(b.facadeStyle));

        const float sw = b.lw - CORR_W;
        const float laneAx = CORR_W + sw * 0.255f, laneBx = CORR_W + sw * 0.745f;
        const float stairDoorZ = STAIR_SD - STAIR_LAND_S * 0.5f, zTopMid = STAIR_LAND_N - 0.35f;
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
