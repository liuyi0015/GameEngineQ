#include "InteriorAudit.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>
#include <stdexcept>

#include "CityWorldGen.h"

namespace city {
namespace {

    bool sameBox(const Box3& a, const Box3& b) {
        return std::fabs(a.minX - b.minX) < 0.02f && std::fabs(a.maxX - b.maxX) < 0.02f &&
               std::fabs(a.minY - b.minY) < 0.02f && std::fabs(a.maxY - b.maxY) < 0.02f &&
               std::fabs(a.minZ - b.minZ) < 0.02f && std::fabs(a.maxZ - b.maxZ) < 0.02f;
    }

    bool containsBox(const std::vector<Box3>& list, const Box3& b) {
        for (const auto& x : list) if (sameBox(x, b)) return true;
        return false;
    }

    // XZ 矩形重叠（允许 shrink 收缩消除贴边假阳性）且竖直区间 (yLo, yHi) 相交
    bool boxIntrusiveBand(const Box3& b, const Box3& zone, float shrinkXZ, float yLo, float yHi) {
        return (b.maxX > zone.minX + shrinkXZ && b.minX < zone.maxX - shrinkXZ &&
                b.maxZ > zone.minZ + shrinkXZ && b.minZ < zone.maxZ - shrinkXZ &&
                b.maxY > yLo + 1e-4f && b.minY < yHi - 1e-4f);
    }

    std::string boxDesc(const BuildingInstance& b, const Box3& bx) {
        const float mx = (bx.minX + bx.maxX) * 0.5f, mz = (bx.minZ + bx.maxZ) * 0.5f;
        float lx, lz;
        b.worldToLocal(mx, mz, lx, lz);
        char buf[160];
        std::snprintf(buf, sizeof(buf), "局部中心(%.2f,%.2f) 宽深(%.2fx%.2f) 高[%.2f,%.2f]",
                      lx, lz, bx.maxX - bx.minX, bx.maxZ - bx.minZ, bx.minY, bx.maxY);
        return buf;
    }

    // 2D 线段与轴对齐矩形相交检测（规范局部坐标，Liang-Barsky）
    bool segmentHitsRectLocal(float ax, float az, float bx, float bz, float x0, float z0, float x1, float z1) {
        const float dx = bx - ax, dz = bz - az;
        float t0 = 0.0f, t1 = 1.0f;
        const float p[4] = {-dx, dx, -dz, dz};
        const float q[4] = {ax - x0, x1 - ax, az - z0, z1 - az};
        for (int i = 0; i < 4; ++i) {
            if (std::fabs(p[i]) < 1e-8f) { if (q[i] < 0.0f) return false; continue; }
            const float r = q[i] / p[i];
            if (p[i] < 0.0f) { if (r > t1) return false; if (r > t0) t0 = r; }
            else { if (r < t0) return false; if (r < t1) t1 = r; }
        }
        return t0 <= t1;
    }

    Box3 localZone(const BuildingInstance& b, float lx0, float lz0, float lx1, float lz1) {
        return b.localBoxToWorld(lx0, lz0, lx1, lz1, 0.0f, 0.0f);
    }

} // namespace

std::vector<BuildingAuditIssue> auditBuildingStructure(const BuildingInstance& b) {
    std::vector<BuildingAuditIssue> out;

    // 1) 可见实心盒碰撞归属检查
    for (const auto& cb : b.interiorBoxes) {
        const Box3& box = cb.box;
        if (containsBox(b.nonSolidDecorBoxes, box)) continue; // 显式声明的非碰撞装饰
        if (containsBox(b.blockers, box) || containsBox(b.supportBoxes, box)) continue;
        out.push_back({"visual_without_collider", "可见室内盒未登记碰撞/支撑（会在物理上穿模）：" + boxDesc(b, box)});
    }

    // 2) 净空保护区检查（楼层局部地面 fy 以上 [0.40, 2.20] 为净空带）
    auto checkZone = [&](const Box3& zone, float fy, const char* label, int floorIdx) {
        const float yLo = fy + 0.40f, yHi = fy + 2.20f;
        for (const auto& bl : b.blockers) {
            if (boxIntrusiveBand(bl, zone, 0.01f, yLo, yHi)) {
                char head[160];
                std::snprintf(head, sizeof(head), "%dF %s 被实体盒侵入：", floorIdx + 1, label);
                out.push_back({"clearance_blocked", std::string(head) + boxDesc(b, bl)});
            }
        }
    };

    const float stairDoorZ = STAIR_SD - STAIR_LAND_S * 0.5f;

    for (int m = 0; m < b.floors; ++m) {
        const float fy = INTERIOR_FLOOR_Y0 + static_cast<float>(m) * FLOOR_H;
        // 走廊净区（预留两侧 0.35m 贴墙余量，避开墙面 ±0.16m）
        checkZone(localZone(b, 0.45f, 0.4f, CORR_W - 0.45f, b.id - 0.4f), fy, "走廊主通道", m);
        // 楼梯门前后净区（门洞宽 ±0.75m，净区取 ±0.5m）
        checkZone(localZone(b, CORR_W - 0.9f, stairDoorZ - 0.5f, CORR_W + 0.9f, stairDoorZ + 0.5f), fy, "楼梯门通行区", m);

        // 全部内门门洞净区（按门墙朝向取缓冲区：沿通行方向 ±0.55m，横向 ±0.36m）
        for (const auto& d : b.interiorDoorsLocal) {
            if (d.alongX) checkZone(localZone(b, d.x - 0.36f, d.z - 0.55f, d.x + 0.36f, d.z + 0.55f), fy, "内门门洞通行区", m);
            else checkZone(localZone(b, d.x - 0.55f, d.z - 0.36f, d.x + 0.55f, d.z + 0.36f), fy, "内门门洞通行区", m);
        }

        // 门口内侧落点到房间中心的直线通路不被家具截断（线段与 box XZ 收缩 0.10m 后相交且在人体高度带内相交即判阻挡）
        if (b.roomDoorPtsLocal.size() == b.roomsLocal.size()) {
            for (size_t ri = 0; ri < b.roomsLocal.size(); ++ri) {
                const auto& rm = b.roomsLocal[ri];
                const float cxL = (rm.x0 + rm.x1) * 0.5f, czL = (rm.z0 + rm.z1) * 0.5f;
                for (const auto& dp : b.roomDoorPtsLocal[ri]) {
                    for (const auto& bl : b.blockers) {
                        if (bl.maxY <= fy + 0.42f || bl.minY >= fy + 1.95f) continue;
                        float x0, z0, x1, z1;
                        b.worldToLocal(bl.minX, bl.minZ, x0, z0);
                        b.worldToLocal(bl.maxX, bl.maxZ, x1, z1);
                        const float minX = std::min(x0, x1) + 0.10f, maxX = std::max(x0, x1) - 0.10f;
                        const float minZ = std::min(z0, z1) + 0.10f, maxZ = std::max(z0, z1) - 0.10f;
                        if (minX >= maxX || minZ >= maxZ) continue;
                        if (!segmentHitsRectLocal(dp.x, dp.z, cxL, czL, minX, minZ, maxX, maxZ)) continue;
                        out.push_back({"room_path_blocked", std::string(std::to_string(m + 1)) + "F 第 " +
                            std::to_string(ri) + " 房间门口到房间中心通路被家具截断：" + boxDesc(b, bl)});
                    }
                }
            }
        }
    }

    // 3) 楼梯沿线净高检查（站立面以上 0.12m ~ 1.90m 区间不得有悬空盒底沿侵入）
    const float innerX0 = CORR_W + PART_T * 0.5f, innerX1 = b.lw - PART_T * 0.5f;
    const float splitX = (innerX0 + innerX1) * 0.5f;
    const float lxA = (innerX0 + splitX) * 0.5f, lxB = (splitX + innerX1) * 0.5f;
    const float zBot = STAIR_SD - STAIR_LAND_S, zTop = STAIR_LAND_N;
    const float halfH = FLOOR_H * 0.5f;
    constexpr int N_STEPS = 12;

    auto checkHeadroom = [&](float lx, float lz, float topY, int storeyIdx, const char* segName) {
        float wx, wz;
        b.localToWorld(lx, lz, wx, wz);
        for (const auto& bx : b.blockers) {
            if (!(wx > bx.minX + 0.03f && wx < bx.maxX - 0.03f && wz > bx.minZ + 0.03f && wz < bx.maxZ - 0.03f)) continue;
            if (bx.minY >= topY + 0.12f && bx.minY < topY + 1.90f) {
                char head[160];
                std::snprintf(head, sizeof(head), "%dF 楼梯段 %s (局部 %.2f,%.2f 站立高 %.2f) 上方净高不足：",
                              storeyIdx + 1, segName, lx, lz, topY);
                out.push_back({"stair_headroom", std::string(head) + boxDesc(b, bx)});
            }
        }
    };

    for (int m = 0; m < b.floors - 1; ++m) {
        const float fy = INTERIOR_FLOOR_Y0 + static_cast<float>(m) * FLOOR_H;
        const float midY = fy + halfH;
        for (int s = 0; s <= 60; ++s) {
            const float t = static_cast<float>(s) / 60.0f;
            const float lzA = zBot + (zTop - zBot) * t;
            const int stepA = std::min(N_STEPS - 1, static_cast<int>(t * N_STEPS));
            checkHeadroom(lxA, lzA, fy + halfH * static_cast<float>(stepA + 1) / N_STEPS, m, "A跑");

            const float lzB = zTop + (zBot - zTop) * t;
            const int stepB = std::min(N_STEPS - 1, static_cast<int>(t * N_STEPS));
            checkHeadroom(lxB, lzB, midY + halfH * static_cast<float>(stepB + 1) / N_STEPS, m, "B跑");
        }
        // 北平台横移通道
        for (int s = 0; s <= 20; ++s) {
            const float lx = innerX0 + 0.4f + (innerX1 - innerX0 - 0.8f) * static_cast<float>(s) / 20.0f;
            checkHeadroom(lx, STAIR_LAND_N * 0.5f, midY, m, "北平台");
        }
    }

    return out;
}

void assertBuildingStructureValid(const BuildingInstance& b) {
    const auto issues = auditBuildingStructure(b);
    if (issues.empty()) return;
    std::ostringstream oss;
    oss << "楼栋结构搭建校验失败 (中心 " << b.cx << "," << b.cz << " 共 " << b.floors << " 层) 发现 "
        << issues.size() << " 处问题，前 12 条：";
    for (size_t i = 0; i < std::min<size_t>(issues.size(), 12); ++i) {
        oss << "\n  [" << issues[i].kind << "] " << issues[i].message;
    }
    throw std::runtime_error(oss.str());
}

} // namespace city
