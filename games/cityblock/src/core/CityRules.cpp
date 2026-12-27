#include "../Config.h"
#include "CityRules.h"

#include <algorithm>
#include <cmath>

namespace city {
namespace {
    constexpr float kPi = 3.14159265358979323846f;

    float approachZero(float v, float amount) {
        if (v > 0.0f) return std::max(0.0f, v - amount);
        if (v < 0.0f) return std::min(0.0f, v + amount);
        return 0.0f;
    }

    float length2(Vec2 v) { return std::sqrt(v.x * v.x + v.z * v.z); }
}

Vec2 carForward(float yawDeg) {
    const float r = yawDeg * kPi / 180.0f;
    return {-std::sin(r), -std::cos(r)};
}

Vec2 carRight(float yawDeg) {
    const float r = yawDeg * kPi / 180.0f;
    return {std::cos(r), -std::sin(r)};
}

void stepCar(CarState& car, float throttle, float steer, bool handbrake, double dt) {
    car.lastImpact = 0.0f;
    if (dt <= 0.0) return;
    const float fdt = static_cast<float>(dt);
    throttle = std::clamp(throttle, -1.0f, 1.0f);
    steer = std::clamp(steer, -1.0f, 1.0f);

    constexpr float maxForward = citycfg::CAR_MAX_FORWARD_SPEED;
    constexpr float maxReverse = citycfg::CAR_MAX_REVERSE_SPEED;

    if (throttle > 0.01f) {
        // 倒车中按油门先刹车再前进
        const float accel = car.speed < -0.3f ? 30.0f : 17.0f;
        car.speed = std::min(maxForward, car.speed + accel * throttle * fdt);
    } else if (throttle < -0.01f) {
        // 前进中按 S 先刹车，停稳后倒车
        const float accel = car.speed > 0.3f ? 30.0f : 12.0f;
        car.speed = std::max(-maxReverse, car.speed + accel * throttle * fdt);
    } else {
        car.speed = approachZero(car.speed, (handbrake ? 26.0f : 6.0f) * fdt);
    }

    if (handbrake && throttle >= 0.0f) {
        car.speed = approachZero(car.speed, 22.0f * fdt);
    }

    // 转向：车头 -Z 旋转关系下右转向使 yawDeg 减小；倒车时方向盘效果反转
    const float absSpeed = std::fabs(car.speed);
    if (absSpeed > 0.15f && std::fabs(steer) > 0.001f) {
        const float speedRamp = std::min(absSpeed / 3.0f, 1.0f);
        const float highSpeedFalloff = 1.0f / (1.0f + absSpeed * 0.024f);
        const float reverseSign = car.speed >= 0.0f ? 1.0f : -1.0f;
        const float hbBoost = handbrake ? 1.45f : 1.0f;
        const float yawRate = -steer * 105.0f * speedRamp * highSpeedFalloff * reverseSign * hbBoost;
        car.yawDeg += yawRate * fdt;
        // 规范到 [-180, 180]
        while (car.yawDeg > 180.0f) car.yawDeg -= 360.0f;
        while (car.yawDeg < -180.0f) car.yawDeg += 360.0f;
    }

    const Vec2 fwd = carForward(car.yawDeg);
    car.x += fwd.x * car.speed * fdt;
    car.z += fwd.z * car.speed * fdt;
}

bool resolveCarCollisions(CarState& car, const std::vector<AABB>& obstacles,
                          float radius, float worldHalfExtent) {
    car.lastImpact = 0.0f;
    bool collided = false;

    auto pushByNormal = [&](float nx, float nz, float overlap) {
        car.x += nx * overlap;
        car.z += nz * overlap;
        const Vec2 fwd = carForward(car.yawDeg);
        float vx = fwd.x * car.speed;
        float vz = fwd.z * car.speed;
        const float vn = vx * nx + vz * nz;
        if (vn < 0.0f) {
            car.lastImpact = std::max(car.lastImpact, -vn);
            vx -= nx * vn; // 去掉撞向墙面的法向分量，保留切向滑行分量
            vz -= nz * vn;
        }
        const float tMag = std::sqrt(vx * vx + vz * vz);
        if (tMag > 0.4f) {
            // 切向滑行：把车头轻微推向墙面切线方向（街机擦墙转向手感），避免标量速度反复投影衰减卡死
            const float tx = vx / tMag, tz = vz / tMag;
            float targetYaw = std::atan2(-tx, -tz) * 180.0f / kPi;
            float diff = targetYaw - car.yawDeg;
            while (diff > 180.0f) diff -= 360.0f;
            while (diff < -180.0f) diff += 360.0f;
            car.yawDeg += diff * 0.28f;
            while (car.yawDeg > 180.0f) car.yawDeg -= 360.0f;
            while (car.yawDeg < -180.0f) car.yawDeg += 360.0f;
            const Vec2 nf = carForward(car.yawDeg);
            const float align = nf.x * tx + nf.z * tz;
            car.speed = (align >= 0.0f ? 1.0f : -1.0f) * tMag * 0.95f;
        } else {
            car.speed = 0.0f; // 正面顶墙且几乎无切向速度时停稳
        }
        collided = true;
    };

    for (int pass = 0; pass < 2; ++pass) { // 两次迭代处理墙角两侧盒同时贴靠
        for (const auto& b : obstacles) {
            const float cx = std::clamp(car.x, b.minX, b.maxX);
            const float cz = std::clamp(car.z, b.minZ, b.maxZ);
            const float dx = car.x - cx;
            const float dz = car.z - cz;
            const float distSq = dx * dx + dz * dz;
            if (distSq >= radius * radius) continue;

            if (distSq > 1e-8f) {
                const float d = std::sqrt(distSq);
                pushByNormal(dx / d, dz / d, radius - d);
            } else {
                // 圆心落在盒内部：沿最小穿透轴推出
                const float dl = car.x - b.minX;
                const float dr = b.maxX - car.x;
                const float dt = car.z - b.minZ;
                const float db = b.maxZ - car.z;
                const float m = std::min({dl, dr, dt, db});
                if (m == dl) pushByNormal(-1.0f, 0.0f, dl + radius);
                else if (m == dr) pushByNormal(1.0f, 0.0f, dr + radius);
                else if (m == dt) pushByNormal(0.0f, -1.0f, dt + radius);
                else pushByNormal(0.0f, 1.0f, db + radius);
            }
        }
    }

    if (worldHalfExtent > 0.0f) {
        const float lim = worldHalfExtent - radius;
        if (car.x < -lim) pushByNormal(1.0f, 0.0f, -lim - car.x);
        if (car.x > lim) pushByNormal(-1.0f, 0.0f, car.x - lim);
        if (car.z < -lim) pushByNormal(0.0f, 1.0f, -lim - car.z);
        if (car.z > lim) pushByNormal(0.0f, -1.0f, car.z - lim);
    }
    return collided;
}

uint32_t DeliveryMission::nextRandom() {
    uint32_t x = rngState;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rngState = (x != 0) ? x : 0x9E3779B9u;
    return rngState;
}

void DeliveryMission::assignNewPair(const std::vector<Vec2>& waypoints, Vec2 carPos) {
    if (waypoints.empty()) {
        pickup = carPos;
        dropoff = carPos;
        orderTimeLimit = 90.0f;
        timeLeft = orderTimeLimit;
        return;
    }
    int bestPickup = static_cast<int>(nextRandom() % waypoints.size());
    for (int attempt = 0; attempt < 60; ++attempt) {
        const int idx = static_cast<int>(nextRandom() % waypoints.size());
        const float d = length2({waypoints[static_cast<size_t>(idx)].x - carPos.x,
                                 waypoints[static_cast<size_t>(idx)].z - carPos.z});
        if (d >= 22.0f || attempt == 59) {
            bestPickup = idx;
            break;
        }
    }
    pickup = waypoints[static_cast<size_t>(bestPickup)];

    int bestDrop = (bestPickup + 1) % static_cast<int>(waypoints.size());
    for (int attempt = 0; attempt < 80; ++attempt) {
        const int idx = static_cast<int>(nextRandom() % waypoints.size());
        if (idx == bestPickup) continue;
        const float d = length2({waypoints[static_cast<size_t>(idx)].x - pickup.x,
                                 waypoints[static_cast<size_t>(idx)].z - pickup.z});
        if (d >= 55.0f || attempt == 79) {
            bestDrop = idx;
            break;
        }
    }
    dropoff = waypoints[static_cast<size_t>(bestDrop)];

    const float dist = length2({dropoff.x - pickup.x, dropoff.z - pickup.z});
    orderTimeLimit = std::clamp(50.0f + dist / 3.5f, 55.0f, 130.0f);
    timeLeft = orderTimeLimit;
    carrying = false;
}

void DeliveryMission::reset(const std::vector<Vec2>& waypoints, uint32_t seed, Vec2 carPos) {
    rngState = seed != 0 ? seed : 1u;
    money = 0;
    deliveredCount = 0;
    assignNewPair(waypoints, carPos);
}

MissionEvents DeliveryMission::update(double dt, Vec2 carPos, const std::vector<Vec2>& waypoints) {
    MissionEvents ev{};
    if (maxTargetRange > 0.0f && distanceToTarget(carPos) > maxTargetRange && !waypoints.empty()) {
        assignNewPair(waypoints, carPos);
    }
    if (dt > 0.0) {
        timeLeft -= static_cast<float>(dt);
    }
    if (timeLeft <= 0.0f) {
        ev.timedOut = true;
        assignNewPair(waypoints, carPos);
        return ev;
    }

    if (!carrying) {
        const float dx = carPos.x - pickup.x, dz = carPos.z - pickup.z;
        if (std::sqrt(dx * dx + dz * dz) <= targetRadius) {
            carrying = true;
            ev.pickedUp = true;
        }
    } else {
        const float dx = carPos.x - dropoff.x, dz = carPos.z - dropoff.z;
        if (std::sqrt(dx * dx + dz * dz) <= targetRadius) {
            ev.delivered = true;
            ev.reward = 50 + static_cast<int>(timeLeft * 1.5f);
            money += ev.reward;
            ++deliveredCount;
            assignNewPair(waypoints, carPos);
        }
    }
    return ev;
}

float DeliveryMission::distanceToTarget(Vec2 carPos) const {
    const Vec2 t = activeTarget();
    return length2({t.x - carPos.x, t.z - carPos.z});
}

} // namespace city
