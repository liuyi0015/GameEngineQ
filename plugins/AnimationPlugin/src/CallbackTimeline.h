//
// 回调时间轨道：在指定时间点触发函数（音效、事件、切状态等），支持循环回卷时跨边界正确触发。
//

#ifndef GAMEENGINEQ_CALLBACKTIMELINE_H
#define GAMEENGINEQ_CALLBACKTIMELINE_H

#include <vector>

#include "Timeline.h"

class CallbackTimeline final : public Timeline {
public:
    CallbackTimeline() = default;
    explicit CallbackTimeline(std::vector<TimerFunc> items);

    void addCallback(double time, std::function<void()> func);
    void updateValue(double timer, double duration) override;
    double naturalDuration() const override { return m_naturalDuration; }

private:
    void sortCallbacks();

    std::vector<TimerFunc> callbacks;
    double m_naturalDuration = 0.0;
    double lastTimer = -1.0; // <0 表示尚未驱动过；再次从 <0 或回卷起点触发 (lastTimer, timer]
};

#endif //GAMEENGINEQ_CALLBACKTIMELINE_H
