//
// 时间轨道基类（动画插件对外扩展接口）：
// 第三方想扩展新的动画效果，只需继承 Timeline 实现 updateValue(timer, duration)，
// 放进 AnimationClip::timelines 即可被驱动，无需修改 AnimationSystem。
//

#ifndef GAMEENGINEQ_TIMELINE_H
#define GAMEENGINEQ_TIMELINE_H
#include <functional>

struct TimerFunc {
    double time = 0.0;                 // 相对时间轴起点的触发时间（秒）
    std::function<void()> func;
};

// 一条轨道
class Timeline {
public:
    virtual ~Timeline() = default;
    virtual void updateValue(double timer, double duration) = 0;

    // 轨道自带自然时长（秒）：用于 AnimationClip 的 duration<=0 时自动推导总时长；默认无自然时长。
    virtual double naturalDuration() const { return 0.0; }
};

#endif //GAMEENGINEQ_TIMELINE_H
