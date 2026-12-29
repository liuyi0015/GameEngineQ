#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>

namespace gameengine {

struct RayVec3f {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

// 通用几何射线：direction 必须为单位向量，maxDistance 为世界单位。
// 不依赖 ECS、SDL 或某一种刚体引擎，场景可用自己的碰撞盒表示做遮挡/拾取查询。
struct Ray3f {
    RayVec3f origin{};
    RayVec3f direction{0.0f, 0.0f, -1.0f};
    float maxDistance = 0.0f;
};

struct RaycastHit3f {
    static constexpr std::size_t npos = std::numeric_limits<std::size_t>::max();

    bool hit = false;
    float distance = 0.0f;
    RayVec3f point{};
    RayVec3f normal{};             // 命中面的外法线；起点在盒内时距离为 0、法线为零向量
    std::size_t colliderIndex = npos; // 在原始输入容器中的序号（批量查询时填写）
};

inline Ray3f makeRay3f(const RayVec3f& origin, const RayVec3f& direction, float maxDistance) {
    Ray3f ray{};
    ray.origin = origin;
    ray.maxDistance = maxDistance;
    const float length = std::sqrt(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z);
    if (length > 1e-8f && std::isfinite(length)) {
        ray.direction = {direction.x / length, direction.y / length, direction.z / length};
    } else {
        ray.direction = {};
        ray.maxDistance = 0.0f;
    }
    return ray;
}

inline Ray3f makeSegmentRay3f(const RayVec3f& start, const RayVec3f& end) {
    const RayVec3f delta{end.x - start.x, end.y - start.y, end.z - start.z};
    const float length = std::sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
    return makeRay3f(start, delta, length);
}

// 射线与轴对齐盒求交。Box 只需公开 minX/minY/minZ/maxX/maxY/maxZ 六个 float 字段。
template<typename Box>
RaycastHit3f raycastAabb(const Ray3f& ray, const Box& box) {
    RaycastHit3f result{};
    if (!(ray.maxDistance >= 0.0f) || !std::isfinite(ray.maxDistance) ||
        !std::isfinite(ray.origin.x) || !std::isfinite(ray.origin.y) || !std::isfinite(ray.origin.z) ||
        !std::isfinite(ray.direction.x) || !std::isfinite(ray.direction.y) || !std::isfinite(ray.direction.z)) {
        return result;
    }

    const float origin[3] = {ray.origin.x, ray.origin.y, ray.origin.z};
    const float direction[3] = {ray.direction.x, ray.direction.y, ray.direction.z};
    const float minV[3] = {box.minX, box.minY, box.minZ};
    const float maxV[3] = {box.maxX, box.maxY, box.maxZ};
    float enter = 0.0f, exit = ray.maxDistance;
    int enterAxis = -1;
    float enterNormal = 0.0f;

    for (int axis = 0; axis < 3; ++axis) {
        if (!std::isfinite(minV[axis]) || !std::isfinite(maxV[axis]) || minV[axis] > maxV[axis]) {
            return result;
        }
        if (std::fabs(direction[axis]) < 1e-8f) {
            if (origin[axis] < minV[axis] || origin[axis] > maxV[axis]) return result;
            continue;
        }

        float nearT = (minV[axis] - origin[axis]) / direction[axis];
        float farT = (maxV[axis] - origin[axis]) / direction[axis];
        float nearNormal = direction[axis] > 0.0f ? -1.0f : 1.0f;
        if (nearT > farT) std::swap(nearT, farT);
        if (nearT > enter) {
            enter = nearT;
            enterAxis = axis;
            enterNormal = nearNormal;
        }
        exit = std::min(exit, farT);
        if (enter > exit) return result;
    }

    result.hit = true;
    result.distance = enter;
    result.point = {
        ray.origin.x + ray.direction.x * enter,
        ray.origin.y + ray.direction.y * enter,
        ray.origin.z + ray.direction.z * enter
    };
    if (enterAxis == 0) result.normal.x = enterNormal;
    else if (enterAxis == 1) result.normal.y = enterNormal;
    else if (enterAxis == 2) result.normal.z = enterNormal;
    return result;
}

// 返回距离最近的未忽略碰撞盒。ignore 返回 true 的盒不会遮挡射线，可用于排除交互目标自身。
template<typename BoxRange, typename IgnorePredicate>
RaycastHit3f raycastClosestAabb(const Ray3f& ray, const BoxRange& boxes, IgnorePredicate&& ignore) {
    RaycastHit3f closest{};
    closest.distance = std::numeric_limits<float>::max();
    std::size_t index = 0;
    for (const auto& box : boxes) {
        const std::size_t currentIndex = index++;
        if (ignore(box)) continue;
        RaycastHit3f candidate = raycastAabb(ray, box);
        if (candidate.hit && candidate.distance < closest.distance) {
            candidate.colliderIndex = currentIndex;
            closest = candidate;
        }
    }
    if (!closest.hit) closest.distance = 0.0f;
    return closest;
}

template<typename BoxRange>
RaycastHit3f raycastClosestAabb(const Ray3f& ray, const BoxRange& boxes) {
    return raycastClosestAabb(ray, boxes, [](const auto&) { return false; });
}

} // namespace gameengine
