#include "CityWorldGen.h"
#include "InteriorAudit.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace city {
namespace {
    struct Rng {
        uint32_t s = 1;
        explicit Rng(uint32_t seed) : s(seed != 0 ? seed : 0x9E3779B9u) {}
        uint32_t next() {
            uint32_t x = s;
            x ^= x << 13;
            x ^= x >> 17;
            x ^= x << 5;
            s = x;
            return x;
        }
        float range(float a, float b) {
            const float u = static_cast<float>((next() >> 8) & 0xFFFFFFu) / 16777216.0f;
            return a + (b - a) * u;
        }
        int intRange(int a, int b) { // [a, b] 闭区间
            if (b <= a) return a;
            return a + static_cast<int>(next() % static_cast<uint32_t>(b - a + 1));
        }
        bool chance(float p) { return range(0.0f, 1.0f) < p; }
    };

    uint32_t mixHash(uint32_t h, uint32_t v) {
        h ^= v + 0x9E3779B9u + (h << 6) + (h >> 2);
        h ^= h >> 16;
        h *= 0x85EBCA6Bu;
        h ^= h >> 13;
        return h;
    }

    uint64_t makeBuildingUid(float cx, float cz) {
        const uint64_t gx = static_cast<uint64_t>(static_cast<int64_t>(std::llround(cx * 16.0f)));
        const uint64_t gz = static_cast<uint64_t>(static_cast<int64_t>(std::llround(cz * 16.0f)));
        return (gx << 32) ^ (gz & 0xFFFFFFFFull) ^ 0xC17B10C4ull;
    }

    struct Rgb { float r, g, b; };

    struct Opening {
        float a = 0.0f, b = 0.0f, h = 0.0f; // 沿墙 u 区间 [a,b] 与洞口高度（相对该层楼板顶）
    };

    // 沿规范局部直线墙生成带门洞的墙段与门楣盒（写入 exterior 或 interior 列表，并同步碰撞 blockers）。
    // alongX=true 表示墙沿局部 x 延伸（fixed 为局部 z 坐标）；返回扣除门洞后的实心 u 区间用于摆窗。
    std::vector<std::pair<float, float>> addWallLine(
        const BuildingInstance& b, bool alongX, float fixed, float u0, float u1,
        float thickness, float floorY, const std::vector<Opening>& openingsIn,
        Rgb color, std::vector<ColoredBox>& drawOut, std::vector<Box3>& blockers) {

        std::vector<Opening> ops;
        for (auto o : openingsIn) {
            o.a = std::max(o.a, u0);
            o.b = std::min(o.b, u1);
            if (o.b - o.a > 0.05f) ops.push_back(o);
        }
        std::sort(ops.begin(), ops.end(), [](const Opening& x, const Opening& y) { return x.a < y.a; });

        auto emitLocalBox = [&](float lx0, float lz0, float lx1, float lz1, float wy0, float wy1) {
            Box3 wb = b.localBoxToWorld(lx0, lz0, lx1, lz1, wy0, wy1);
            ColoredBox cb{wb, color.r, color.g, color.b, 1.0f};
            drawOut.push_back(cb);
            blockers.push_back(wb);
        };

        auto uBox = [&](float ua, float ub, float wy0, float wy1) {
            if (ub - ua < 0.02f || wy1 - wy0 < 0.02f) return;
            if (alongX) emitLocalBox(ua, fixed - thickness * 0.5f, ub, fixed + thickness * 0.5f, wy0, wy1);
            else emitLocalBox(fixed - thickness * 0.5f, ua, fixed + thickness * 0.5f, ub, wy0, wy1);
        };

        std::vector<std::pair<float, float>> solidIntervals;
        float cursor = u0;
        const float wallTop = floorY + FLOOR_H;
        for (const auto& o : ops) {
            if (o.a > cursor) {
                uBox(cursor, o.a, floorY, wallTop);
                solidIntervals.emplace_back(cursor, o.a);
            }
            uBox(o.a, o.b, floorY + o.h, wallTop); // 门楣（洞口上方实体墙）
            cursor = std::max(cursor, o.b);
        }
        if (u1 > cursor) {
            uBox(cursor, u1, floorY, wallTop);
            solidIntervals.emplace_back(cursor, u1);
        }
        return solidIntervals;
    }

    // 2D 线段是否与矩形相交（含内部），用于检测“门口到房间中心通道不被家具挡住”
    bool segmentIntersectsRect(float ax, float az, float bx, float bz,
                               float minX, float minZ, float maxX, float maxZ) {
        const float dx = bx - ax, dz = bz - az;
        float t0 = 0.0f, t1 = 1.0f;
        auto clip = [&](float p, float q) {
            if (std::fabs(p) < 1e-8f) return q >= 0.0f;
            const float r = q / p;
            if (p < 0.0f) {
                if (r > t1) return false;
                if (r > t0) t0 = r;
            } else {
                if (r < t0) return false;
                if (r < t1) t1 = r;
            }
            return true;
        };
        if (!clip(-dx, ax - minX)) return false;
        if (!clip(dx, maxX - ax)) return false;
        if (!clip(-dz, az - minZ)) return false;
        if (!clip(dz, maxZ - az)) return false;
        return t0 <= t1;
    }

    float rectDist(float x, float z, float x0, float z0, float x1, float z1) {
        const float cx = std::clamp(x, x0, x1);
        const float cz = std::clamp(z, z0, z1);
        return std::sqrt((x - cx) * (x - cx) + (z - cz) * (z - cz));
    }

    void placeFurnitureForRoom(BuildingInstance& b, const FloorRoomLocal& room,
                               const std::vector<Vec2>& doorPtsCanonical, BuildingKind kind,
                               uint32_t seed, float floorY) {
        Rng rng(seed);
        struct Cand { float x0, z0, x1, z1, h; Rgb col; };
        std::vector<Cand> cands;
        const float margin = 0.34f;
        const float w = room.x1 - room.x0, d = room.z1 - room.z0;
        const float midX = (room.x0 + room.x1) * 0.5f, midZ = (room.z0 + room.z1) * 0.5f;

        // 沿四面墙生成候选家具（种类决定尺寸/颜色/密度），摆完仍保留中间活动空间
        auto addWallCandidates = [&](int side) {
            const float wallLen = (side < 2) ? w : d;
            const int slots = std::max(1, static_cast<int>((wallLen - 1.4f) / 2.0f));
            for (int s = 0; s < slots; ++s) {
                const float u = ((side < 2 ? room.x0 : room.z0)) + (static_cast<float>(s) + 0.5f) * wallLen / slots;
                float depth = 0.72f, width = 1.5f, h = 1.0f;
                Rgb col{0.55f, 0.38f, 0.24f};
                switch (kind) {
                    case BuildingKind::Shop:
                        depth = 0.65f; width = 1.65f; h = 1.45f; col = {0.78f, 0.80f, 0.82f};
                        if (s == 0) { depth = 0.75f; width = 1.9f; h = 0.92f; col = {0.32f, 0.36f, 0.40f}; }
                        break;
                    case BuildingKind::Cafe:
                        depth = 0.85f; width = 0.85f; h = 0.76f; col = {0.62f, 0.43f, 0.27f};
                        if (s % 3 == 1) { depth = 0.55f; width = 2.0f; h = 1.05f; col = {0.30f, 0.20f, 0.14f}; }
                        break;
                    case BuildingKind::Apartment:
                        if (s % 3 == 0) { depth = 2.05f; width = 1.55f; h = 0.56f; col = {0.42f, 0.56f, 0.78f}; } // 床
                        else if (s % 3 == 1) { depth = 0.85f; width = 1.85f; h = 0.78f; col = {0.66f, 0.48f, 0.36f}; } // 沙发
                        else { depth = 0.58f; width = 1.5f; h = 1.88f; col = {0.50f, 0.35f, 0.22f}; } // 衣柜
                        break;
                    case BuildingKind::Office:
                        depth = 0.75f; width = 1.45f; h = 0.76f; col = {0.74f, 0.63f, 0.46f}; // 办公桌
                        if (s % 4 == 3) { depth = 0.48f; width = 1.1f; h = 1.65f; col = {0.46f, 0.49f, 0.53f}; } // 文件柜
                        break;
                    case BuildingKind::Warehouse:
                        depth = 0.95f; width = 2.2f; h = 1.85f; col = {0.36f, 0.42f, 0.50f}; // 货架
                        if (s % 3 == 2) { depth = 0.75f; width = 0.75f; h = 1.1f; col = {0.72f, 0.55f, 0.32f}; } // 纸箱堆
                        break;
                }
                const float hw = width * 0.5f;
                if (side == 0) { // 北墙 (z = z0)
                    cands.push_back({u - hw, room.z0 + margin, u + hw, room.z0 + margin + depth, h, col});
                } else if (side == 1) { // 南墙 (z = z1)
                    cands.push_back({u - hw, room.z1 - margin - depth, u + hw, room.z1 - margin, h, col});
                } else if (side == 2) { // 西墙 (x = x0)
                    // 西墙与南/北不同：深度沿 x、宽度沿 z，床等旋转摆放更自然
                    const float hd = width * 0.5f;
                    (void)hd;
                    cands.push_back({room.x0 + margin, u - hw, room.x0 + margin + std::min(depth, 0.95f), u + hw, h, col});
                    if (kind == BuildingKind::Apartment && s % 3 == 0) {
                        cands.back().x1 = room.x0 + margin + 2.05f;
                        cands.back().z0 = u - 0.78f; cands.back().z1 = u + 0.78f;
                    }
                } else { // 东墙 (x = x1)
                    const float dd = (kind == BuildingKind::Apartment && s % 3 == 0) ? 2.05f : depth;
                    cands.push_back({room.x1 - margin - dd, u - hw, room.x1 - margin, u + hw, h, col});
                }
            }
        };
        addWallCandidates(0);
        addWallCandidates(1);
        if (d > 5.5f) { addWallCandidates(2); addWallCandidates(3); }

        // 洗牌（确定性 Fisher-Yates）
        for (int i = static_cast<int>(cands.size()) - 1; i > 0; --i) {
            const int j = rng.intRange(0, i);
            std::swap(cands[static_cast<size_t>(i)], cands[static_cast<size_t>(j)]);
        }

        std::vector<Cand> accepted;
        const int maxItems = std::clamp(static_cast<int>(w * d / 11.0f), 2, 7);
        for (const auto& c : cands) {
            if (static_cast<int>(accepted.size()) >= maxItems) break;
            // 边界夹紧校验
            if (c.x0 < room.x0 + 0.22f || c.x1 > room.x1 - 0.22f ||
                c.z0 < room.z0 + 0.22f || c.z1 > room.z1 - 0.22f) continue;
            // 房间中心至少留出半径 1.05m 活动空地
            if (rectDist(midX, midZ, c.x0, c.z0, c.x1, c.z1) < 1.05f) continue;
            // 每个门口落点不贴家具，且到房间中心的直线通道不被家具挡住
            bool ok = true;
            for (const auto& dp : doorPtsCanonical) {
                if (rectDist(dp.x, dp.z, c.x0, c.z0, c.x1, c.z1) < 1.45f) { ok = false; break; }
                if (segmentIntersectsRect(dp.x, dp.z, midX, midZ,
                                          c.x0 - 0.36f, c.z0 - 0.36f, c.x1 + 0.36f, c.z1 + 0.36f)) {
                    ok = false; break;
                }
            }
            if (!ok) continue;
            for (const auto& a : accepted) {
                if (c.x0 < a.x1 + 0.55f && c.x1 + 0.55f > a.x0 &&
                    c.z0 < a.z1 + 0.55f && c.z1 + 0.55f > a.z0) { ok = false; break; }
            }
            if (!ok) continue;
            accepted.push_back(c);
        }

        for (const auto& a : accepted) {
            Box3 wb = b.localBoxToWorld(a.x0, a.z0, a.x1, a.z1, floorY, floorY + a.h);
            b.interiorBoxes.push_back(ColoredBox{wb, a.col.r, a.col.g, a.col.b, 1.0f});
            b.blockers.push_back(wb);
            b.supportBoxes.push_back(wb); // 家具顶面也可站立（跳跃时）
        }
    }

    Rgb floorColorFor(BuildingKind kind) {
        switch (kind) {
            case BuildingKind::Shop: return {0.80f, 0.82f, 0.84f};
            case BuildingKind::Cafe: return {0.58f, 0.44f, 0.32f};
            case BuildingKind::Apartment: return {0.70f, 0.57f, 0.42f};
            case BuildingKind::Office: return {0.56f, 0.60f, 0.66f};
            case BuildingKind::Warehouse: return {0.56f, 0.56f, 0.58f};
        }
        return {0.75f, 0.75f, 0.75f};
    }
}

const char* buildingKindName(BuildingKind kind) {
    switch (kind) {
        case BuildingKind::Shop: return "便利店";
        case BuildingKind::Cafe: return "咖啡馆";
        case BuildingKind::Apartment: return "公寓";
        case BuildingKind::Office: return "写字楼";
        case BuildingKind::Warehouse: return "仓库";
    }
    return "建筑";
}

void BuildingInstance::localToWorld(float lx, float lz, float& wx, float& wz) const {
    const float dx = lx - iw * 0.5f, dz = lz - id * 0.5f;
    switch (rot & 3) {
        case 0: wx = cx + dx; wz = cz + dz; break;
        case 1: wx = cx - dz; wz = cz + dx; break;
        case 2: wx = cx - dx; wz = cz - dz; break;
        default: wx = cx + dz; wz = cz - dx; break;
    }
}

void BuildingInstance::worldToLocal(float wx, float wz, float& lx, float& lz) const {
    const float dx = wx - cx, dz = wz - cz;
    switch (rot & 3) {
        case 0: lx = dx + iw * 0.5f; lz = dz + id * 0.5f; break;
        case 1: lx = dz + iw * 0.5f; lz = -dx + id * 0.5f; break;
        case 2: lx = -dx + iw * 0.5f; lz = -dz + id * 0.5f; break;
        default: lx = -dz + iw * 0.5f; lz = dx + id * 0.5f; break;
    }
}

Box3 BuildingInstance::localBoxToWorld(float lx0, float lz0, float lx1, float lz1, float wy0, float wy1) const {
    float x0, z0, x1, z1, x2, z2, x3, z3;
    localToWorld(lx0, lz0, x0, z0);
    localToWorld(lx1, lz0, x1, z1);
    localToWorld(lx1, lz1, x2, z2);
    localToWorld(lx0, lz1, x3, z3);
    Box3 b;
    b.minX = std::min({x0, x1, x2, x3});
    b.maxX = std::max({x0, x1, x2, x3});
    b.minZ = std::min({z0, z1, z2, z3});
    b.maxZ = std::max({z0, z1, z2, z3});
    b.minY = wy0;
    b.maxY = wy1;
    return b;
}

BuildingInstance generateBuilding(const BuildingSpec& spec) {
    BuildingInstance b{};
    b.uid = spec.uid != 0 ? spec.uid : makeBuildingUid(spec.cx, spec.cz);
    b.seed = spec.seed;
    b.cx = spec.cx; b.cz = spec.cz;
    b.iw = spec.iw; b.id = spec.id;
    b.rot = ((spec.rot % 4) + 4) % 4;
    b.floors = std::clamp(spec.floors, 2, 8);
    b.facadeStyle = spec.facadeStyle;
    b.prefabInterior = spec.prefabInterior;
    b.groundKind = spec.groundKind;
    b.upperKind = spec.upperKind;
    b.wallR = spec.wallR; b.wallG = spec.wallG; b.wallB = spec.wallB;
    b.accentR = spec.accentR; b.accentG = spec.accentG; b.accentB = spec.accentB;
    b.lw = std::clamp(b.iw * 0.42f, 8.4f, 9.4f);

    Rng rng(spec.seed ^ 0x5BD1E995u);
    const float slabT = 0.24f;
    if (!spec.shellOnly) {
    const int k = (b.id - STAIR_SD) >= 14.2f ? 3 : 2;
    const float exactRowH = (b.id - STAIR_SD) / static_cast<float>(k);

    // 1) 房间矩形（规范局部坐标）：先左列 k 间，再右列 k+1 间
    std::vector<FloorRoomLocal> rooms;
    for (int r = 0; r < k; ++r) {
        const float z0 = STAIR_SD + r * exactRowH;
        rooms.push_back(FloorRoomLocal{CORR_W, z0, b.lw, z0 + exactRowH});
    }
    std::vector<float> zBounds{0.0f, STAIR_SD};
    for (int r = 1; r < k; ++r) zBounds.push_back(STAIR_SD + r * exactRowH);
    zBounds.push_back(b.id);
    for (int j = 0; j <= k; ++j) {
        rooms.push_back(FloorRoomLocal{b.lw, zBounds[static_cast<size_t>(j)], b.iw, zBounds[static_cast<size_t>(j + 1)]});
    }
    b.roomsLocal = rooms;

    // 房间门口内侧落点（规范局部 x,z 存在 Vec3f 的 x,z 字段），供家具避让与通道校验
    std::vector<std::vector<Vec2>> doorPtsLocal(rooms.size());

    // 预生成内隔墙洞口（整条墙线合并一次生成，绝无重复盒或缺口）
    // 走廊东墙 x = CORR_W：楼梯门 + 左列各房间走廊门
    std::vector<Opening> corrEastOpenings;
    const float stairDoorZ = STAIR_SD - STAIR_LAND_S * 0.5f; // 7.7m（落在南侧平台 z∈[6.6,8.8] 正中）
    corrEastOpenings.push_back(Opening{stairDoorZ - 0.75f, stairDoorZ + 0.75f, INT_DOOR_H});
    for (int r = 0; r < k; ++r) {
        const auto& rm = rooms[static_cast<size_t>(r)];
        const float zc = (rm.z0 + rm.z1) * 0.5f;
        corrEastOpenings.push_back(Opening{zc - INT_DOOR_W * 0.5f, zc + INT_DOOR_W * 0.5f, INT_DOOR_H});
        doorPtsLocal[static_cast<size_t>(r)].push_back(Vec2{CORR_W + 0.95f, zc});
    }

    // 左右分隔墙 x = lw：左列 r 与右列 r+1 之间的门（z 行区间完全对齐）
    std::vector<Opening> dividerOpenings;
    for (int r = 0; r < k; ++r) {
        const auto& lm = rooms[static_cast<size_t>(r)];
        const float zc = (lm.z0 + lm.z1) * 0.5f;
        dividerOpenings.push_back(Opening{zc - INT_DOOR_W * 0.5f, zc + INT_DOOR_W * 0.5f, INT_DOOR_H});
        doorPtsLocal[static_cast<size_t>(r)].push_back(Vec2{b.lw - 0.95f, zc});
        const size_t rightIdx = static_cast<size_t>(k + 1 + r); // R_{r+1} 索引 = k + (r+1)
        doorPtsLocal[rightIdx].push_back(Vec2{b.lw + 0.95f, zc});
    }

    // z 水平隔墙线：STAIR_SD 线（楼梯间南墙段 + R0/R1 之间带门）+ 内部行界（可加少量环路门）
    std::vector<std::pair<float, std::vector<Opening>>> hWalls;
    {
        std::vector<Opening> ops;
        // R_0 与 R_1 之间在 x ∈ [lw, iw] 上的门（x 重叠宽度 = iw-lw ≥ 7.4m，取中点安全）
        const float rxMid = (b.lw + b.iw) * 0.5f;
        ops.push_back(Opening{rxMid - INT_DOOR_W * 0.5f, rxMid + INT_DOOR_W * 0.5f, INT_DOOR_H});
        const float rxDoorPtsZ = STAIR_SD;
        doorPtsLocal[static_cast<size_t>(k)].push_back(Vec2{rxMid, rxDoorPtsZ - 0.95f});   // R_0 在 z=STAIR_SD 北侧房内
        doorPtsLocal[static_cast<size_t>(k + 1)].push_back(Vec2{rxMid, rxDoorPtsZ + 0.95f}); // R_1 在南侧房内
        hWalls.emplace_back(STAIR_SD, ops);
    }
    for (int r = 1; r < k; ++r) {
        const float zc = STAIR_SD + r * exactRowH;
        std::vector<Opening> ops;
        // 左列相邻房间环门（50% 概率）
        if (!b.prefabInterior && rng.chance(0.5f)) {
            const float lxMid = (CORR_W + b.lw) * 0.5f;
            ops.push_back(Opening{lxMid - INT_DOOR_W * 0.5f, lxMid + INT_DOOR_W * 0.5f, INT_DOOR_H});
            doorPtsLocal[static_cast<size_t>(r - 1)].push_back(Vec2{lxMid, zc - 0.95f});
            doorPtsLocal[static_cast<size_t>(r)].push_back(Vec2{lxMid, zc + 0.95f});
        }
        // 右列相邻房间环门（40% 概率）
        if (!b.prefabInterior && rng.chance(0.4f)) {
            const float rxMid = (b.lw + b.iw) * 0.5f;
            ops.push_back(Opening{rxMid - INT_DOOR_W * 0.5f, rxMid + INT_DOOR_W * 0.5f, INT_DOOR_H});
            doorPtsLocal[static_cast<size_t>(k + r)].push_back(Vec2{rxMid, zc - 0.95f});
            doorPtsLocal[static_cast<size_t>(k + r + 1)].push_back(Vec2{rxMid, zc + 0.95f});
        }
        hWalls.emplace_back(zc, ops);
    }

    // 汇总全部内门门洞（含楼梯门）供 InteriorAudit 逐一检查门洞净空；roomDoorPtsLocal 供门口->房间中心通路检查
    b.interiorDoorsLocal.push_back(DoorLocal{CORR_W, stairDoorZ, false});
    for (int r = 0; r < k; ++r) {
        const float zc = (rooms[static_cast<size_t>(r)].z0 + rooms[static_cast<size_t>(r)].z1) * 0.5f;
        b.interiorDoorsLocal.push_back(DoorLocal{CORR_W, zc, false});
        b.interiorDoorsLocal.push_back(DoorLocal{b.lw, zc, false});
    }
    b.interiorDoorsLocal.push_back(DoorLocal{(b.lw + b.iw) * 0.5f, STAIR_SD, true});
    for (const auto& hw : hWalls) {
        if (std::fabs(hw.first - STAIR_SD) < 1e-3f) continue;
        for (const auto& op : hw.second) {
            b.interiorDoorsLocal.push_back(DoorLocal{(op.a + op.b) * 0.5f, hw.first, true});
        }
    }
    b.roomDoorPtsLocal = doorPtsLocal;

    // 2) 楼梯几何：双跑 + 北平台 + 南楼层平台（层高 H = FLOOR_H）
    // 两跑铺满楼梯间两侧内墙之间的净宽并在中线相接：不留“梯段贴墙窄沟”或“两梯段之间深沟”，杜绝从缝里掉下半空卡进台阶。
    // 踏步/平台盒同一份 Box3 同时进 interiorBoxes（显示）、supportBoxes（站立）、blockers（推挤），杜绝显示与碰撞两张皮。
    const float innerX0 = CORR_W + PART_T * 0.5f;
    const float innerX1 = b.lw - PART_T * 0.5f;
    const float splitX = (innerX0 + innerX1) * 0.5f;
    const float laneA_x0 = innerX0, laneA_x1 = splitX;
    const float laneB_x0 = splitX, laneB_x1 = innerX1;
    const float zBot = STAIR_SD - STAIR_LAND_S; // 6.6m（坡道下端 z）
    const float zTop = STAIR_LAND_N;           // 1.8m（北平台与 A 跑顶端交界 z）

    // 3) 楼板（一楼全板；2..floors 层南侧平台实心 + 走廊/东块实心，楼梯坡道上方留洞；屋顶全板在外墙组）
    const Rgb groundFloorCol = floorColorFor(b.groundKind);
    {
        Box3 g0 = b.localBoxToWorld(0.0f, 0.0f, b.iw, b.id, INTERIOR_FLOOR_Y0 - 0.16f, INTERIOR_FLOOR_Y0);
        b.interiorBoxes.push_back(ColoredBox{g0, groundFloorCol.r, groundFloorCol.g, groundFloorCol.b, 1.0f});
        b.supportBoxes.push_back(g0);
    }

    for (int m = 0; m < b.floors; ++m) {
        const float fy = INTERIOR_FLOOR_Y0 + static_cast<float>(m) * FLOOR_H;
        const BuildingKind kind = (m == 0) ? b.groundKind : b.upperKind;
        const Rgb fCol = floorColorFor(kind);
        const Rgb partCol{0.86f, 0.84f, 0.80f};
        const Rgb stepCol{0.64f, 0.65f, 0.68f};

        // 内隔墙与楼板（所有 m >= 1 的楼板也作为本层吊顶）
        addWallLine(b, false, CORR_W, 0.0f, b.id, PART_T, fy, corrEastOpenings, partCol, b.interiorBoxes, b.blockers);
        addWallLine(b, false, b.lw, 0.0f, b.id, PART_T, fy, dividerOpenings, partCol, b.interiorBoxes, b.blockers);
        for (const auto& hw : hWalls) {
            addWallLine(b, true, hw.first, CORR_W, b.iw, PART_T, fy, hw.second, partCol, b.interiorBoxes, b.blockers);
        }

        if (m >= 1) {
            const float holeZ = STAIR_SD - STAIR_LAND_S; // 6.6
            const Box3 slabRects[3] = {
                b.localBoxToWorld(0.0f, 0.0f, CORR_W, b.id, fy - slabT, fy),
                b.localBoxToWorld(CORR_W, holeZ, b.iw, b.id, fy - slabT, fy),
                b.localBoxToWorld(b.lw, 0.0f, b.iw, holeZ, fy - slabT, fy)
            };
            for (const auto& sb : slabRects) {
                b.interiorBoxes.push_back(ColoredBox{sb, fCol.r, fCol.g, fCol.b, 1.0f});
                b.supportBoxes.push_back(sb);
            }
        }

        // 通往下一层的两段楼梯（仅 m < floors-1 时存在）
        if (m < b.floors - 1) {
            const float midY = fy + FLOOR_H * 0.5f;
            Box3 ml = b.localBoxToWorld(innerX0, 0.0f, innerX1, STAIR_LAND_N, midY - slabT, midY);
            b.interiorBoxes.push_back(ColoredBox{ml, fCol.r, fCol.g, fCol.b, 1.0f});
            b.supportBoxes.push_back(ml);
            b.blockers.push_back(ml); // 低平台下沿同时挡人（1.56m 净高钻不进去），平台上的人因高于跨步阈值自动忽略

            // 12 级真实踏步：每级为 0.30m 厚的阶梯盒（相邻级重叠 0.15m 不漏缝，底面沿坡抬升不垂到地面），
            // 同一盒既显示又作支撑与侧壁碰撞。低于跨步高 0.37m 的踏步不挡水平移动，上方踏步不压下层净高。
            constexpr int N_STEPS = 12;
            const float stepThick = 0.30f;
            for (int s = 0; s < N_STEPS; ++s) {
                const float t0 = static_cast<float>(s) / N_STEPS;
                const float t1 = static_cast<float>(s + 1) / N_STEPS;
                const float za0 = zBot + (zTop - zBot) * t0, za1 = zBot + (zTop - zBot) * t1;
                const float ah = fy + (FLOOR_H * 0.5f) * t1;
                Box3 sa = b.localBoxToWorld(laneA_x0, std::min(za0, za1), laneA_x1, std::max(za0, za1),
                                            std::max(fy, ah - stepThick), ah);
                b.interiorBoxes.push_back(ColoredBox{sa, stepCol.r, stepCol.g, stepCol.b, 1.0f});
                b.supportBoxes.push_back(sa);
                b.blockers.push_back(sa);

                const float zb0 = zTop + (zBot - zTop) * t0, zb1 = zTop + (zBot - zTop) * t1;
                const float bh = midY + (FLOOR_H * 0.5f) * t1;
                Box3 sb = b.localBoxToWorld(laneB_x0, std::min(zb0, zb1), laneB_x1, std::max(zb0, zb1),
                                            std::max(fy, bh - stepThick), bh);
                b.interiorBoxes.push_back(ColoredBox{sb, stepCol.r, stepCol.g, stepCol.b, 1.0f});
                b.supportBoxes.push_back(sb);
                b.blockers.push_back(sb);
            }
        }

        // 家具（按房间独立种子）
        for (size_t ri = 0; ri < rooms.size(); ++ri) {
            if (!b.prefabInterior) {
                const uint32_t roomSeed = mixHash(spec.seed, static_cast<uint32_t>(m * 977 + ri * 131 + 7));
                placeFurnitureForRoom(b, rooms[ri], doorPtsLocal[ri], kind, roomSeed, fy);
            }
            // 每个房间一盏吸顶灯具盒；预制体楼的房间灯光由 JSON 预制体灯具提供（公共点光池只管走廊灯）
            const float cxL = (rooms[ri].x0 + rooms[ri].x1) * 0.5f;
            const float czL = (rooms[ri].z0 + rooms[ri].z1) * 0.5f;
            float lxW, lzW;
            b.localToWorld(cxL, czL, lxW, lzW);
            if (!b.prefabInterior) b.lampPoints.push_back(Vec3f{lxW, fy + FLOOR_H - 0.30f, lzW});
            Box3 lampBox = b.localBoxToWorld(cxL - 0.45f, czL - 0.45f, cxL + 0.45f, czL + 0.45f,
                                             fy + FLOOR_H - 0.28f, fy + FLOOR_H - 0.22f);
            b.interiorBoxes.push_back(ColoredBox{lampBox, 1.0f, 0.96f, 0.84f, 1.0f});
            b.nonSolidDecorBoxes.push_back(lampBox); // 高处吸顶灯盘不参与碰撞，显式登记避免误判“画出来不挡人”
        }
        // 走廊吸顶灯（3~4 盏）
        for (float zL = 3.2f; zL < b.id - 1.0f; zL += 4.8f) {
            float lxW, lzW;
            b.localToWorld(CORR_W * 0.5f, zL, lxW, lzW);
            b.lampPoints.push_back(Vec3f{lxW, fy + FLOOR_H - 0.30f, lzW});
            Box3 lampBox = b.localBoxToWorld(CORR_W * 0.5f - 0.35f, zL - 0.35f, CORR_W * 0.5f + 0.35f, zL + 0.35f,
                                             fy + FLOOR_H - 0.28f, fy + FLOOR_H - 0.22f);
            b.interiorBoxes.push_back(ColoredBox{lampBox, 1.0f, 0.96f, 0.84f, 1.0f});
            b.nonSolidDecorBoxes.push_back(lampBox);
        }
    } // for floors
    } // !shellOnly：室内房间/楼梯/家具/灯具到此为止

    // 4) 外墙（含三个外门门洞、窗玻璃与窗台、一层雨棚招牌、屋顶女儿墙）——并入外观网格（远处也显示完整外壳）
    const Rgb wallCol{b.wallR, b.wallG, b.wallB};
    const Rgb trimCol{0.88f, 0.87f, 0.84f};
    const Rgb glassCol{0.13f, 0.19f, 0.26f};

    struct ExtWallDesc { bool alongX; float fixed; float u0; float u1; float outwardSign; bool isFront; };
    const float halfT = WALL_T * 0.5f;
    const ExtWallDesc extWalls[4] = {
        {true,  b.id, -halfT, b.iw + halfT, +1.0f, true},  // 南前墙（正门）
        {true,  0.0f, -halfT, b.iw + halfT, -1.0f, false}, // 北墙（走廊北门）
        {false, 0.0f, 0.0f, b.id, -1.0f, false},           // 西墙（侧门）
        {false, b.iw, 0.0f, b.id, +1.0f, false},           // 东墙
    };

    for (int m = 0; m < b.floors; ++m) {
        const float fy = INTERIOR_FLOOR_Y0 + static_cast<float>(m) * FLOOR_H;
        for (int wi = 0; wi < 4; ++wi) {
            const auto& ew = extWalls[wi];
            std::vector<Opening> ops;
            if (m == 0) {
                if (wi == 0 || wi == 1) ops.push_back(Opening{CORR_W * 0.5f - 1.0f, CORR_W * 0.5f + 1.0f, EXT_DOOR_H});
                else if (wi == 2) {
                    const float zSideDoor = STAIR_SD + (b.id - STAIR_SD) * 0.5f;
                    ops.push_back(Opening{zSideDoor - 1.0f, zSideDoor + 1.0f, EXT_DOOR_H});
                }
            }
            const size_t wallStart = b.wallBoxes.size();
            auto solidIntervals = addWallLine(b, ew.alongX, ew.fixed, ew.u0, ew.u1, WALL_T, fy, ops, wallCol,
                                              b.wallBoxes, b.blockers);
            for (size_t wi2 = wallStart; wi2 < b.wallBoxes.size(); ++wi2) {
                b.exteriorBoxes.push_back(b.wallBoxes[wi2]);
            }

            // 自定义立面风格的外墙窗/屋顶由 TownExterior 统一生成，跳过旧的重复方窗盒
            if (b.facadeStyle != FacadeStyle::Standard) continue;

            // 沿实心墙段摆 3D 窗玻璃与窗台（绝不覆盖门洞，不共面闪烁）
            for (const auto& iv : solidIntervals) {
                const float segLen = iv.second - iv.first;
                if (segLen < 2.2f) continue;
                const int nWin = std::max(1, static_cast<int>(segLen / 2.8f));
                const float spacing = segLen / static_cast<float>(nWin);
                for (int wI = 0; wI < nWin; ++wI) {
                    const float uc = iv.first + (static_cast<float>(wI) + 0.5f) * spacing;
                    const float ww = std::min(m == 0 ? 1.85f : 1.45f, spacing - 0.55f);
                    if (ww < 0.6f) continue;
                    const float sillH = (m == 0) ? 0.62f : 0.95f;
                    const float wh = (m == 0) ? 1.95f : 1.62f;
                    const float wyA = fy + sillH, wyB = wyA + wh;
                    // 玻璃中心位于外墙外表面略外侧 0.015m（厚 0.05 -> 凸出外表面 0.04m）
                    const float gFixed = ew.fixed + ew.outwardSign * (halfT + 0.015f);
                    Box3 gBox;
                    if (ew.alongX) gBox = b.localBoxToWorld(uc - ww * 0.5f, std::min(gFixed - 0.025f, gFixed + 0.025f),
                                                           uc + ww * 0.5f, std::max(gFixed - 0.025f, gFixed + 0.025f), wyA, wyB);
                    else gBox = b.localBoxToWorld(std::min(gFixed - 0.025f, gFixed + 0.025f), uc - ww * 0.5f,
                                                  std::max(gFixed - 0.025f, gFixed + 0.025f), uc + ww * 0.5f, wyA, wyB);
                    const float shade = rng.range(0.85f, 1.18f);
                    b.exteriorBoxes.push_back(ColoredBox{gBox, glassCol.r * shade, glassCol.g * shade, glassCol.b * shade, 1.0f});

                    // 窗台与窗眉压条
                    const float tFixed = ew.fixed + ew.outwardSign * (halfT + 0.05f);
                    Box3 sBox, tBox;
                    if (ew.alongX) {
                        sBox = b.localBoxToWorld(uc - ww * 0.5f - 0.08f, std::min(tFixed - 0.06f, tFixed + 0.06f),
                                                 uc + ww * 0.5f + 0.08f, std::max(tFixed - 0.06f, tFixed + 0.06f), wyA - 0.08f, wyA);
                        tBox = b.localBoxToWorld(uc - ww * 0.5f - 0.06f, std::min(tFixed - 0.05f, tFixed + 0.05f),
                                                 uc + ww * 0.5f + 0.06f, std::max(tFixed - 0.05f, tFixed + 0.05f), wyB, wyB + 0.07f);
                    } else {
                        sBox = b.localBoxToWorld(std::min(tFixed - 0.06f, tFixed + 0.06f), uc - ww * 0.5f - 0.08f,
                                                 std::max(tFixed - 0.06f, tFixed + 0.06f), uc + ww * 0.5f + 0.08f, wyA - 0.08f, wyA);
                        tBox = b.localBoxToWorld(std::min(tFixed - 0.05f, tFixed + 0.05f), uc - ww * 0.5f - 0.06f,
                                                 std::max(tFixed - 0.05f, tFixed + 0.05f), uc + ww * 0.5f + 0.06f, wyB, wyB + 0.07f);
                    }
                    b.exteriorBoxes.push_back(ColoredBox{sBox, trimCol.r, trimCol.g, trimCol.b, 1.0f});
                    b.exteriorBoxes.push_back(ColoredBox{tBox, trimCol.r, trimCol.g, trimCol.b, 1.0f});
                }
            }

            // 一层前墙雨棚与招牌
            if (m == 0 && ew.isFront) {
                const float uA = std::max(0.0f, CORR_W * 0.5f - 1.6f);
                const float uB = std::min(b.iw, CORR_W * 0.5f + 5.4f);
                Box3 aw = b.localBoxToWorld(uA, b.id + halfT - 0.05f, uB, b.id + halfT + 1.45f,
                                            fy + EXT_DOOR_H + 0.25f, fy + EXT_DOOR_H + 0.43f);
                b.exteriorBoxes.push_back(ColoredBox{aw, b.accentR, b.accentG, b.accentB, 1.0f});
                Box3 sign = b.localBoxToWorld(uA, b.id + halfT - 0.02f, uB, b.id + halfT + 0.14f,
                                              fy + EXT_DOOR_H + 0.48f, fy + EXT_DOOR_H + 1.02f);
                b.exteriorBoxes.push_back(ColoredBox{sign, b.accentR * 0.92f, b.accentG * 0.92f, b.accentB * 0.92f, 1.0f});
            }
        }

        // 三个外门的室外门前点
        if (m == 0) {
            float px, pz, py;
            b.localToWorld(CORR_W * 0.5f, b.id + 1.5f, px, pz);
            py = groundHeightAtCity(px, pz);
            b.exteriorDoorPoints.push_back(Vec3f{px, py, pz});
            b.localToWorld(CORR_W * 0.5f, -1.5f, px, pz);
            py = groundHeightAtCity(px, pz);
            b.exteriorDoorPoints.push_back(Vec3f{px, py, pz});
            b.localToWorld(-1.5f, STAIR_SD + (b.id - STAIR_SD) * 0.5f, px, pz);
            py = groundHeightAtCity(px, pz);
            b.exteriorDoorPoints.push_back(Vec3f{px, py, pz});
        }
    }

    // 5) 屋顶全板 + 女儿墙 + 屋顶设备间体块（归入外观网格）
    const float roofY = INTERIOR_FLOOR_Y0 + static_cast<float>(b.floors) * FLOOR_H;
    Box3 roof = b.localBoxToWorld(-halfT, -halfT, b.iw + halfT, b.id + halfT, roofY - slabT, roofY);
    if (b.facadeStyle == FacadeStyle::Standard) {
        b.exteriorBoxes.push_back(ColoredBox{roof, 0.42f, 0.43f, 0.46f, 1.0f});
    } else if (!spec.shellOnly) {
        // 自定义外观：顶层天花楼板放进室内网格并保留屋顶支撑，外部屋顶造型由 TownExterior 画
        b.interiorBoxes.push_back(ColoredBox{roof, 0.42f, 0.43f, 0.46f, 1.0f});
    }
    if (!spec.shellOnly) b.supportBoxes.push_back(roof);
    if (b.facadeStyle != FacadeStyle::Standard) {
        Box3 outer = b.localBoxToWorld(-halfT, -halfT, b.iw + halfT, b.id + halfT, 0.0f, roofY);
        b.footprint = AABB{outer.minX, outer.minZ, outer.maxX, outer.maxZ};
        if (!spec.shellOnly) assertBuildingStructureValid(b);
        return b;
    }
    const float ptH = 0.72f;
    const Box3 parapets[4] = {
        b.localBoxToWorld(-halfT, -halfT, b.iw + halfT, halfT, roofY, roofY + ptH),
        b.localBoxToWorld(-halfT, b.id - halfT, b.iw + halfT, b.id + halfT, roofY, roofY + ptH),
        b.localBoxToWorld(-halfT, 0.0f, halfT, b.id, roofY, roofY + ptH),
        b.localBoxToWorld(b.iw - halfT, 0.0f, b.iw + halfT, b.id, roofY, roofY + ptH)
    };
    for (const auto& p : parapets) {
        b.exteriorBoxes.push_back(ColoredBox{p, b.wallR * 0.88f, b.wallG * 0.88f, b.wallB * 0.88f, 1.0f});
    }
    Box3 penthouse = b.localBoxToWorld(CORR_W + 0.4f, 0.5f, b.lw - 0.4f, STAIR_SD - 2.0f, roofY, roofY + 2.4f);
    b.exteriorBoxes.push_back(ColoredBox{penthouse, b.wallR * 0.82f, b.wallG * 0.82f, b.wallB * 0.82f, 1.0f});

    // 6) 外轮廓 AABB（外墙外沿）
    Box3 outer = b.localBoxToWorld(-halfT, -halfT, b.iw + halfT, b.id + halfT, 0.0f, roofY);
    b.footprint = AABB{outer.minX, outer.minZ, outer.maxX, outer.maxZ};
    if (!spec.shellOnly) assertBuildingStructureValid(b);
    return b;
}

BuildingSpec buildingSpecFromInstance(const BuildingInstance& b) {
    BuildingSpec s{};
    s.uid = b.uid; s.seed = b.seed;
    s.cx = b.cx; s.cz = b.cz; s.iw = b.iw; s.id = b.id; s.rot = b.rot;
    s.floors = b.floors; s.groundKind = b.groundKind; s.upperKind = b.upperKind;
    s.wallR = b.wallR; s.wallG = b.wallG; s.wallB = b.wallB;
    s.accentR = b.accentR; s.accentG = b.accentG; s.accentB = b.accentB;
    s.facadeStyle = b.facadeStyle; s.prefabInterior = b.prefabInterior;
    return s;
}

bool computeChunkCoord(float wx, float wz, int& cx, int& cz) {
    cx = static_cast<int>(std::floor((wx + ROAD_HALF_WIDTH) / CHUNK_PITCH));
    cz = static_cast<int>(std::floor((wz + ROAD_HALF_WIDTH) / CHUNK_PITCH));
    return true;
}

ChunkData generateChunkData(int cx, int cz, uint32_t worldSeed) {
    ChunkData cd{};
    cd.cx = cx; cd.cz = cz;
    cd.minX = static_cast<float>(cx) * CHUNK_PITCH - ROAD_HALF_WIDTH;
    cd.maxX = cd.minX + CHUNK_PITCH;
    cd.minZ = static_cast<float>(cz) * CHUNK_PITCH - ROAD_HALF_WIDTH;
    cd.maxZ = cd.minZ + CHUNK_PITCH;

    const float baseX = static_cast<float>(cx) * CHUNK_PITCH;
    const float baseZ = static_cast<float>(cz) * CHUNK_PITCH;

    static const float wallPalette[7][3] = {
        {0.80f, 0.62f, 0.50f}, // 暖砖橙
        {0.85f, 0.80f, 0.68f}, // 米黄
        {0.68f, 0.72f, 0.78f}, // 灰蓝
        {0.78f, 0.52f, 0.44f}, // 砖红
        {0.62f, 0.72f, 0.64f}, // 豆青灰
        {0.86f, 0.84f, 0.80f}, // 米白
        {0.62f, 0.58f, 0.56f}, // 暖石灰
    };

    auto makeSpec = [&](float cxW, float czW, float iw, float id, int rot, int lotSalt) {
        uint32_t h = mixHash(worldSeed, mixHash(static_cast<uint32_t>(cx * 73856093 ^ cz * 19349663), static_cast<uint32_t>(lotSalt)));
        Rng r(h);
        BuildingSpec s{};
        s.uid = makeBuildingUid(cxW, czW);
        s.seed = h;
        s.cx = cxW; s.cz = czW; s.iw = iw; s.id = id; s.rot = rot;
        s.groundKind = static_cast<BuildingKind>(r.intRange(0, 4));
        const int uk = r.intRange(0, 9);
        s.upperKind = uk < 5 ? BuildingKind::Apartment : (uk < 8 ? BuildingKind::Office : BuildingKind::Warehouse);
        if (s.groundKind == BuildingKind::Warehouse) s.floors = r.intRange(2, 3);
        else if (s.groundKind == BuildingKind::Shop || s.groundKind == BuildingKind::Cafe) s.floors = r.intRange(2, 4);
        else s.floors = r.intRange(3, 5);
        const int wc = r.intRange(0, 6);
        s.wallR = wallPalette[wc][0]; s.wallG = wallPalette[wc][1]; s.wallB = wallPalette[wc][2];
        switch (s.groundKind) {
            case BuildingKind::Shop: s.accentR = 0.86f; s.accentG = 0.30f; s.accentB = 0.22f; break;
            case BuildingKind::Cafe: s.accentR = 0.42f; s.accentG = 0.22f; s.accentB = 0.18f; break;
            case BuildingKind::Apartment: s.accentR = 0.28f; s.accentG = 0.46f; s.accentB = 0.66f; break;
            case BuildingKind::Office: s.accentR = 0.20f; s.accentG = 0.56f; s.accentB = 0.62f; break;
            case BuildingKind::Warehouse: s.accentR = 0.86f; s.accentG = 0.62f; s.accentB = 0.20f; break;
        }
        return s;
    };

    // 街区地块局部坐标 u, v ∈ [13, 99]（道路中心线为 0，路缘人行道 9..13，4 个 39m 地块由 8m 小巷分隔）
    const float lotOrigins[2] = {13.0f, 60.0f};
    for (int lz = 0; lz < 2; ++lz) {
        for (int lx = 0; lx < 2; ++lx) {
            const int lotIdx = lz * 2 + lx;
            Rng lr(mixHash(worldSeed, mixHash(static_cast<uint32_t>(cx * 928371 + cz * 689287), static_cast<uint32_t>(lotIdx + 17))));
            const float u0 = lotOrigins[lx], v0 = lotOrigins[lz];
            if (lr.chance(0.55f)) {
                // 单栋中大型楼（2~5 层），正门朝向本街区的两条外侧街之一
                const int rotOuter = (lx == 0) ? 1 : 3; // 西向 (-X) 或 东向 (+X)
                const int rotPerp = (lz == 0) ? 2 : 0;  // 北向 (-Z) 或 南向 (+Z)
                const int rot = lr.chance(0.5f) ? rotOuter : rotPerp;
                const float iw = lr.chance(0.5f) ? 20.0f : 23.0f;
                const float id = lr.chance(0.5f) ? 22.0f : 25.0f;
                const float jx = lr.range(-1.5f, 1.5f), jz = lr.range(-1.5f, 1.5f);
                const float bcx = baseX + u0 + 19.5f + jx, bcz = baseZ + v0 + 19.5f + jz;
                cd.buildings.push_back(generateBuilding(makeSpec(bcx, bcz, iw, id, rot, lotIdx * 10)));
            } else {
                // 双联临街商铺：两栋 16m 宽小店并排，中间 3m 窄巷，正门统一朝外侧 Z 街
                const int rot = (lz == 0) ? 2 : 0; // rot=2 正门面朝 -Z，rot=0 面朝 +Z
                const float idA = lr.chance(0.5f) ? 20.0f : 22.0f;
                const float idB = lr.chance(0.5f) ? 20.0f : 22.0f;
                const float bcz = baseZ + v0 + 19.5f;
                cd.buildings.push_back(generateBuilding(makeSpec(baseX + u0 + 9.8f, bcz, 16.0f, idA, rot, lotIdx * 10 + 1)));
                cd.buildings.push_back(generateBuilding(makeSpec(baseX + u0 + 29.2f, bcz, 16.0f, idB, rot, lotIdx * 10 + 2)));
            }
        }
    }

    // 人行道与小巷上的可撞飞纸箱/垃圾桶（路缘外沿人行道带 9.8..11.8m，避开路口与斑马线）
    int propSalt = 0;
    for (float sideU : {10.6f, 11.5f}) {
        for (float t : {-36.0f, -18.0f, 24.0f, 42.0f}) {
            if ((propSalt++ % 2) != 0) {
                PropSpawn p{};
                p.x = baseX + sideU; p.z = baseZ + CHUNK_PITCH * 0.5f + t;
                p.sy = (propSalt % 3 == 0) ? 1.1f : 0.85f;
                p.sx = (p.sy > 1.0f) ? 0.72f : 0.85f; p.sz = p.sx;
                if (p.sy > 1.0f) { p.r = 0.22f; p.g = 0.40f; p.b = 0.32f; }
                cd.props.push_back(p);
            }
            if ((propSalt % 3) != 0) {
                PropSpawn p{};
                p.x = baseX + CHUNK_PITCH * 0.5f - t; p.z = baseZ + sideU;
                p.sy = (propSalt % 4 == 0) ? 1.1f : 0.85f;
                p.sx = (p.sy > 1.0f) ? 0.72f : 0.85f; p.sz = p.sx;
                if (p.sy > 1.0f) { p.r = 0.22f; p.g = 0.40f; p.b = 0.32f; }
                cd.props.push_back(p);
            }
        }
    }
    return cd;
}

std::vector<Vec2> generateRoadWaypointsNear(float wx, float wz, int ringRadius) {
    std::vector<Vec2> out;
    const int kx0 = static_cast<int>(std::llround(wx / CHUNK_PITCH));
    const int kz0 = static_cast<int>(std::llround(wz / CHUNK_PITCH));
    const float stops[4] = {-40.0f, -24.0f, 24.0f, 40.0f};
    for (int dx = -ringRadius; dx <= ringRadius; ++dx) {
        for (int dz = -ringRadius; dz <= ringRadius; ++dz) {
            const float rx = static_cast<float>(kx0 + dx) * CHUNK_PITCH;
            const float rz = static_cast<float>(kz0 + dz) * CHUNK_PITCH;
            for (float t : stops) {
                out.push_back(Vec2{rx + 4.5f, rz + t});
                out.push_back(Vec2{rx + t, rz + 4.5f});
            }
        }
    }
    return out;
}

} // namespace city
