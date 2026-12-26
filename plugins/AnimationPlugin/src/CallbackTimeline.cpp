#include "CallbackTimeline.h"

#include <algorithm>

CallbackTimeline::CallbackTimeline(std::vector<TimerFunc> items)
    : callbacks(std::move(items)) {
    sortCallbacks();
}

void CallbackTimeline::addCallback(double time, std::function<void()> func) {
    if (time < 0.0 || !func) {
        return;
    }
    callbacks.push_back({time, std::move(func)});
    sortCallbacks();
}

void CallbackTimeline::sortCallbacks() {
    std::stable_sort(callbacks.begin(), callbacks.end(), [](const TimerFunc& a, const TimerFunc& b) {
        return a.time < b.time;
    });
    m_naturalDuration = callbacks.empty() ? 0.0 : callbacks.back().time;
}

void CallbackTimeline::updateValue(double timer, double duration) {
    if (callbacks.empty()) {
        lastTimer = timer;
        return;
    }

    auto fireRange = [this](double lowExclusive, double highInclusive) {
        for (const auto& cb : callbacks) {
            if (cb.time > lowExclusive && cb.time <= highInclusive && cb.func) {
                cb.func();
            }
        }
    };

    const bool wrapped = (lastTimer >= 0.0 && timer < lastTimer);
    if (wrapped) {
        // 循环回卷：先把上一圈剩余段触发完（受 duration 约束，duration<=0 时不限上界），再触发新一圈开头段
        if (duration > 0.0) {
            fireRange(lastTimer, duration);
        } else {
            fireRange(lastTimer, 1e30);
        }
        fireRange(-1.0, timer);
    } else {
        const double low = lastTimer < 0.0 ? -1.0 : lastTimer;
        fireRange(low, timer);
    }
    lastTimer = timer;
}
