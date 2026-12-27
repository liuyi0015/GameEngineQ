#pragma once

// RayTracePlugin 内部容量参数（每次渲染采样数、递归深度等按次调参项仍在 RayRenderSettings 里传）。
namespace raytrace::config {
    // BVH 递归叶子最大三角形数（<= 该值不再二分拆分）
    inline constexpr int kBvhLeafTriangles = 4;

    // 遍历 BVH 时用的显式栈容量（替代源码里写死的 stack[64]）。
    // BVH 按中位二分构建，深度约为 log2(三角形数)，64 对常规百万面场景已非常宽裕。
    inline constexpr int kBvhTraversalStackSize = 64;
}
