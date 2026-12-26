#ifndef GAMEENGINEQ_VALUETIMELINE_H
#define GAMEENGINEQ_VALUETIMELINE_H

#include <functional>
#include <utility>

#include "Easing.h"
#include "Timeline.h"

// 通用数值插值轨道：把 [m_from, m_to] 按缓动函数插值后经 setter 写入目标。
// T 支持 float / glm::vec2 等支持 (to - from) * float + from 运算的类型。
// 默认缓动为 easeOutCubic（先快后慢）；传入自己的 EaseFunc 可换成任意曲线（如 anim::linear、anim::easeInQuad）。
template <typename T>
class ValueTimeline final : public Timeline {
public:
    using EaseFunc = std::function<float(float)>;
    using Setter = std::function<void(const T&)>;

    ValueTimeline(T fromValue, T toValue, double durationSeconds, Setter setter,
                  EaseFunc ease = anim::easeOutCubic)
        : m_from(std::move(fromValue)), m_to(std::move(toValue)),
          m_duration(durationSeconds < 0.0 ? 0.0 : durationSeconds),
          m_setter(std::move(setter)), m_ease(std::move(ease)) {
    }

    void updateValue(double timer, double duration) override {
        if (!m_setter) return;
        // 轨道自身配置了正时长时优先用自己的时长（允许同一 AnimationClip 内不同轨道不同时长）；
        // 自身时长 <=0 时退化为使用 AnimationClip 传入的有效时长。
        const double effectiveDuration = m_duration > 0.0 ? m_duration : duration;
        float u = 1.0f;
        if (effectiveDuration > 0.0) {
            u = static_cast<float>(timer / effectiveDuration);
            if (u < 0.0f) u = 0.0f;
            else if (u > 1.0f) u = 1.0f;
        }
        if (u >= 1.0f) {
            m_setter(m_to); // 精确落到终值，避免浮点插值尾差
            return;
        }
        const float k = m_ease ? m_ease(u) : u;
        m_setter(m_from + (m_to - m_from) * k);
    }

    double naturalDuration() const override { return m_duration; }

private:
    T m_from{};
    T m_to{};
    double m_duration = 0.0;
    Setter m_setter;
    EaseFunc m_ease;
};

#endif //GAMEENGINEQ_VALUETIMELINE_H
