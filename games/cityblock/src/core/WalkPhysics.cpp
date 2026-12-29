#include "WalkPhysics.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace city {
namespace {
    bool insideRect(float x, float z, float minX, float maxX, float minZ, float maxZ) {
        return x >= minX && x <= maxX && z >= minZ && z <= maxZ;
    }

    float pointBoxDistSq(float x, float z, const Box3& b) {
        const float cx = std::clamp(x, b.minX, b.maxX);
        const float cz = std::clamp(z, b.minZ, b.maxZ);
        const float dx = x - cx, dz = z - cz;
        return dx * dx + dz * dz;
    }
}

float RampSurface::heightAt(float x, float z) const {
    const float c = alongX ? x : z;
    float t = (c - c0) / (c1 - c0);
    t = std::clamp(t, 0.0f, 1.0f);
    return h0 + t * (h1 - h0);
}

float groundHeightAtCity(float wx, float wz) {
    const float rx = std::round(wx / CHUNK_PITCH) * CHUNK_PITCH;
    const float rz = std::round(wz / CHUNK_PITCH) * CHUNK_PITCH;
    const float dx = std::fabs(wx - rx);
    const float dz = std::fabs(wz - rz);
    if (dx < ROAD_HALF_WIDTH || dz < ROAD_HALF_WIDTH) return ROAD_Y;
    return SIDEWALK_Y;
}

float sampleWalkSupport(float x, float z, float refY, float maxStep,
                        const std::vector<Box3>& supportBoxes,
                        const std::vector<RampSurface>& ramps,
                        float fallbackY) {
    float best = fallbackY;
    float bestCand = -1e30f;
    bool found = false;
    const float limit = refY + maxStep;
    for (const auto& b : supportBoxes) {
        if (!insideRect(x, z, b.minX, b.maxX, b.minZ, b.maxZ)) continue;
        if (b.maxY <= limit && (!found || b.maxY > bestCand)) {
            found = true;
            bestCand = b.maxY;
        }
    }
    for (const auto& r : ramps) {
        if (!insideRect(x, z, r.minX, r.maxX, r.minZ, r.maxZ)) continue;
        const float h = r.heightAt(x, z);
        if (h <= limit && (!found || h > bestCand)) {
            found = true;
            bestCand = h;
        }
    }
    return found ? bestCand : best;
}

bool blockedByStepSurface(float x, float z, float feetY, float maxStep,
                          const std::vector<Box3>& supportBoxes,
                          const std::vector<RampSurface>& ramps) {
    const float lo = feetY + maxStep + 1e-4f;
    const float hi = feetY + 2.1f;
    for (const auto& b : supportBoxes) {
        if (!insideRect(x, z, b.minX, b.maxX, b.minZ, b.maxZ)) continue;
        // 支撑盒是 0.24m 厚的楼板，底面在 maxY-0.24；高于脚且低于身高的板沿视为阻挡
        const float bottom = b.minY;
        if (b.maxY > lo && bottom < hi) return true;
    }
    for (const auto& r : ramps) {
        if (!insideRect(x, z, r.minX, r.maxX, r.minZ, r.maxZ)) continue;
        const float h = r.heightAt(x, z);
        if (h > lo && h < hi) return true;
    }
    return false;
}

Vec3f interactionEffectOrigin(const Vec3f& focus, const Vec3f& viewer,
                              const std::vector<Box3>& targetBoxes) {
    Vec3f dir{viewer.x - focus.x, viewer.y - focus.y, viewer.z - focus.z};
    const float len = std::sqrt(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
    if (len > 1e-5f) {
        dir.x /= len;
        dir.y /= len;
        dir.z /= len;
    } else {
        dir = {0.0f, 0.0f, 1.0f};
    }

    // 无碰撞盒的小物件也离锚点 0.40m；有碰撞盒时至少越过沿观察者方向的最近出口再多 0.16m。
    float offset = 0.40f;
    const float origin[3] = {focus.x, focus.y, focus.z};
    const float delta[3] = {dir.x, dir.y, dir.z};
    for (const Box3& box : targetBoxes) {
        const float minV[3] = {box.minX, box.minY, box.minZ};
        const float maxV[3] = {box.maxX, box.maxY, box.maxZ};
        float enter = 0.0f, exit = std::numeric_limits<float>::max();
        bool intersects = true;
        for (int axis = 0; axis < 3; ++axis) {
            if (std::fabs(delta[axis]) < 1e-8f) {
                if (origin[axis] < minV[axis] || origin[axis] > maxV[axis]) {
                    intersects = false;
                    break;
                }
                continue;
            }
            float t0 = (minV[axis] - origin[axis]) / delta[axis];
            float t1 = (maxV[axis] - origin[axis]) / delta[axis];
            if (t0 > t1) std::swap(t0, t1);
            enter = std::max(enter, t0);
            exit = std::min(exit, t1);
            if (exit < enter) {
                intersects = false;
                break;
            }
        }
        if (intersects && exit >= 0.0f) offset = std::max(offset, exit + 0.16f);
    }
    return {focus.x + dir.x * offset, focus.y + dir.y * offset, focus.z + dir.z * offset};
}

bool resolveWalkerCircle(float& x, float& z, float feetY,
                         const std::vector<Box3>& blockers, float radius) {
    bool any = false;
    for (int iter = 0; iter < 6; ++iter) {
        bool moved = false;
        for (const auto& b : blockers) {
            if (b.maxY <= feetY + WALK_STEP_UP - 0.01f) continue; // 低于跨步高度的坎不挡水平移动（走上去）
            if (b.minY >= feetY + WALKER_HEIGHT) continue;         // 头顶以上的门楣/上层墙不挡人
            const float cx = std::clamp(x, b.minX, b.maxX);
            const float cz = std::clamp(z, b.minZ, b.maxZ);
            const float dx = x - cx, dz = z - cz;
            const float d2 = dx * dx + dz * dz;
            if (d2 >= radius * radius) continue;
            if (d2 > 1e-10f) {
                const float d = std::sqrt(d2);
                const float p = radius - d + 1e-4f;
                x += (dx / d) * p;
                z += (dz / d) * p;
            } else {
                const float dl = std::fabs(x - b.minX), dr = std::fabs(b.maxX - x);
                const float dt = std::fabs(z - b.minZ), db = std::fabs(b.maxZ - z);
                const float m = std::min({dl, dr, dt, db});
                if (m == dl) x = b.minX - radius - 1e-4f;
                else if (m == dr) x = b.maxX + radius + 1e-4f;
                else if (m == dt) z = b.minZ - radius - 1e-4f;
                else z = b.maxZ + radius + 1e-4f;
            }
            moved = true;
            any = true;
        }
        if (!moved) break;
    }
    return any;
}

void stepWalker(WalkerState& w, const WalkerInput& input, double dt,
                const std::vector<Box3>& supportBoxes,
                const std::vector<RampSurface>& ramps,
                const std::vector<Box3>& blockers,
                float groundFallbackY) {
    if (dt <= 0.0) return;
    const float fdt = static_cast<float>(dt);
    const float totalDX = input.velX * fdt;
    const float totalDZ = input.velZ * fdt;
    const float dist = std::sqrt(totalDX * totalDX + totalDZ * totalDZ);
    const int steps = std::max(1, static_cast<int>(std::ceil(dist / 0.10f)));

    for (int s = 0; s < steps; ++s) {
        float nx = w.x + totalDX / steps;
        float nz = w.z + totalDZ / steps;
        resolveWalkerCircle(nx, nz, w.y, blockers);
        if (blockedByStepSurface(nx, nz, w.y, WALK_STEP_UP, supportBoxes, ramps)) {
            float tx1 = nx, tz1 = w.z, tx2 = w.x, tz2 = nz;
            resolveWalkerCircle(tx1, tz1, w.y, blockers);
            resolveWalkerCircle(tx2, tz2, w.y, blockers);
            const bool okX = !blockedByStepSurface(tx1, tz1, w.y, WALK_STEP_UP, supportBoxes, ramps);
            const bool okZ = !blockedByStepSurface(tx2, tz2, w.y, WALK_STEP_UP, supportBoxes, ramps);
            if (okX) {
                w.x = tx1; w.z = tz1;
            } else if (okZ) {
                w.x = tx2; w.z = tz2;
            }
        } else {
            w.x = nx;
            w.z = nz;
        }
    }

    const float fallback = groundFallbackY;
    float support = sampleWalkSupport(w.x, w.z, w.y, WALK_STEP_UP, supportBoxes, ramps, fallback);

    if (input.jump && w.grounded) {
        w.vy = 4.8f;
        w.grounded = false;
    }

    if (w.grounded) {
        if (w.y - support <= 0.55f) {
            w.y = support; // 贴台阶/斜坡平滑升降
        } else {
            w.grounded = false;
            w.vy = 0.0f;   // 走出高台边缘，进入下落
        }
    }

    if (!w.grounded) {
        const float oldY = w.y;
        w.vy -= 14.0f * fdt;
        w.y += w.vy * fdt;
        // 头顶碰撞（跳跃撞天花板）
        if (w.vy > 0.0f) {
            for (const auto& b : supportBoxes) {
                if (!insideRect(w.x, w.z, b.minX, b.maxX, b.minZ, b.maxZ)) continue;
                if (b.minY >= oldY + WALKER_HEIGHT - 0.05f && w.y + WALKER_HEIGHT > b.minY) {
                    w.y = b.minY - WALKER_HEIGHT;
                    w.vy = 0.0f;
                    break;
                }
            }
        }
        support = sampleWalkSupport(w.x, w.z, std::max(w.y, oldY), 0.05f, supportBoxes, ramps, fallback);
        if (w.vy <= 0.0f && w.y <= support) {
            w.y = support;
            w.vy = 0.0f;
            w.grounded = true;
        }
    }

    // 跨步抬升或落地后按最终脚底高度再推挤一次：防止“抬脚高度变化后身体嵌进高一级的侧壁”出现单帧穿模。
    resolveWalkerCircle(w.x, w.z, w.y, blockers);
}

} // namespace city
