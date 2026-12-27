#ifndef GAMEENGINEQ_EASING_H
#define GAMEENGINEQ_EASING_H

#include <cmath>

// 动画缓动插值函数库：输入输出均为归一化进度 t ∈ [0,1]（越界自动截断到 [0,1]），纯函数无副作用。
// 缓出（EaseOut）即“先快后慢”：起始斜率大、末尾斜率趋于 0，适合落子滑动、面板弹出等自然减速动画。
namespace anim {
    inline float clamp01(float t) {
        return t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    }

    inline float linear(float t) {
        return clamp01(t);
    }

    // 先慢后快（缓入）：起始斜率小。
    inline float easeInQuad(float t) {
        t = clamp01(t);
        return t * t;
    }

    // 先快后慢（二次缓出）：f(t) = 1 - (1-t)^2，f(0.5)=0.75。
    inline float easeOutQuad(float t) {
        t = clamp01(t);
        const float u = 1.0f - t;
        return 1.0f - u * u;
    }

    // 先快后慢（三次缓出）：f(t) = 1 - (1-t)^3，减速比 easeOutQuad 更明显，f(0.5)=0.875。
    inline float easeOutCubic(float t) {
        t = clamp01(t);
        const float u = 1.0f - t;
        return 1.0f - u * u * u;
    }

    // 先慢后快再慢（对称缓入缓出）。
    inline float easeInOutQuad(float t) {
        t = clamp01(t);
        if (t < 0.5f) return 2.0f * t * t;
        const float u = 1.0f - t;
        return 1.0f - 2.0f * u * u;
    }

    // 落地弹跳缓出（标准 n1=7.5625, d1=2.75 分段抛物线）：f(0)=0, f(1)=1，中途多次回弹。
    inline float easeOutBounce(float t) {
        t = clamp01(t);
        constexpr float n1 = 7.5625f, d1 = 2.75f;
        if (t < 1.0f / d1) {
            return n1 * t * t;
        } else if (t < 2.0f / d1) {
            const float x = t - 1.5f / d1;
            return n1 * x * x + 0.75f;
        } else if (t < 2.5f / d1) {
            const float x = t - 2.25f / d1;
            return n1 * x * x + 0.9375f;
        } else {
            const float x = t - 2.625f / d1;
            return n1 * x * x + 0.984375f;
        }
    }

    // 弹性缓出（指数衰减正弦）：f(0)=0, f(1)=1，超出 1 后震荡收敛。
    inline float easeOutElastic(float t) {
        t = clamp01(t);
        if (t <= 0.0f) return 0.0f;
        if (t >= 1.0f) return 1.0f;
        constexpr float kPi = 3.14159265358979323846f;
        const float c4 = (2.0f * kPi) / 3.0f;
        return -std::pow(2.0f, 10.0f * t - 10.0f) * std::sin((t * 10.0f - 10.75f) * c4);
    }

    // 周期正弦振荡：t 为周期计数（t=0、1、2 均回到中点 0），返回范围 [-1, 1]。
    // 乘振幅加中心值即可做循环浮动或抖动（如 center + intensity * (1-t) * oscillateSine(t*freq)）。
    inline float oscillateSine(float t, float cycles = 1.0f) {
        constexpr float kTwoPi = 6.28318530717958647692f;
        return std::sin(t * kTwoPi * cycles);
    }
}

#endif //GAMEENGINEQ_EASING_H
