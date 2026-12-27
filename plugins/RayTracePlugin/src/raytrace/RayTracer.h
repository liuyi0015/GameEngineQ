//
// RayTracePlugin：纯 CPU 光线追踪器接口与 BVH 加速结构。
//

#ifndef GAMEENGINEQ_RAYTRACER_H
#define GAMEENGINEQ_RAYTRACER_H

#include "RayTraceTypes.h"

// 最近命中信息（t 为射线参数距离）
struct RayHit {
    float t = 0.0f;
    float u = 0.0f; // 重心坐标 u（对应 v1）
    float v = 0.0f; // 重心坐标 v（对应 v2）
    int triangleIndex = -1;
};

// 轴对齐包围盒与 BVH 加速结构（中位数分割构建，公开供单测与暴力求交对拍）。
class RayBvh {
public:
    explicit RayBvh(const std::vector<RayTriangle>& triangles);

    // 最近命中查询（rayDir 需归一化；tMin 起算距离，tMax 最大距离，初始传无穷大即可）
    bool intersectClosest(const glm::vec3& origin, const glm::vec3& dir, float tMin, float& ioTMax, RayHit& outHit) const;
    // 遮挡快速查询：在 maxDist 范围内是否存在任意遮挡物（阴影射线专用，命中即返回）
    bool occluded(const glm::vec3& origin, const glm::vec3& dir, float tMin, float maxDist) const;

private:
    struct Node {
        glm::vec3 bmin{0.0f}, bmax{0.0f};
        int left = -1, right = -1; // 内部子节点下标（-1 表示叶子）
        int start = 0, count = 0;  // 叶子在 indices 中的区间
    };
    const std::vector<RayTriangle>& tris; // 非拥有引用：调用方保证生命周期覆盖 Bvh
    std::vector<Node> nodes;
    std::vector<int> indices; // 重排后的三角形下标表

    int buildNode(int start, int count);
};

// 纯函数渲染入口：从场景快照渲染整张图像（内部自动多线程并行，结果与线程数无关）。
// 不访问全局可变状态，同一 snapshot 多次调用结果逐字节一致。
RayImage renderRayTrace(const RaySceneSnapshot& snapshot);

#endif //GAMEENGINEQ_RAYTRACER_H
