#ifndef GAMEENGINEQ_EASING_H
#define GAMEENGINEQ_EASING_H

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
}

#endif //GAMEENGINEQ_EASING_H
