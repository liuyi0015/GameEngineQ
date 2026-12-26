#include "TestFramework.h"

#include "AnimationClip.h"
#include "CallbackTimeline.h"

#include <memory>
#include <vector>

namespace {
    class RecordingTimeline final : public Timeline {
    public:
        RecordingTimeline() = default;
        explicit RecordingTimeline(double naturalDuration) : m_natural(naturalDuration) {}

        void updateValue(const double timer, const double duration) override {
            timers.push_back(timer);
            durations.push_back(duration);
        }
        double naturalDuration() const override { return m_natural; }

        std::vector<double> timers;
        std::vector<double> durations;
    private:
        double m_natural = 0.0;
    };
}

TEST_CASE("animation/clip forwards time and duration to every timeline") {
    AnimationClip clip;
    clip.loop = false;
    clip.duration = 2.0;
    auto timeline = std::make_shared<RecordingTimeline>();
    clip.timelines.push_back(timeline);

    clip.update(0.5);
    clip.update(0.25);

    CHECK_EQ(timeline->timers.size(), 2u);
    CHECK_NEAR(timeline->timers[0], 0.5, 1e-12);
    CHECK_NEAR(timeline->timers[1], 0.75, 1e-12);
    CHECK_NEAR(timeline->durations[0], 2.0, 1e-12);
}

TEST_CASE("animation/clip wraps looping time") {
    AnimationClip clip;
    clip.loop = true;
    clip.duration = 1.0;
    auto timeline = std::make_shared<RecordingTimeline>();
    clip.timelines.push_back(timeline);

    clip.update(2.25);

    CHECK_EQ(timeline->timers.size(), 1u);
    CHECK_NEAR(timeline->timers[0], 0.25, 1e-12);
}

TEST_CASE("animation/clip duration zero does not hang and derives natural duration from timelines") {
    // duration=0 且 loop=true 不能死循环
    AnimationClip zeroClip;
    auto t = std::make_shared<RecordingTimeline>();
    zeroClip.timelines.push_back(t);
    zeroClip.update(0.5);
    CHECK_EQ(t->timers.size(), 1u);
    CHECK_NEAR(t->timers[0], 0.0, 1e-12);

    // 显式 duration<=0 时自动取各轨道 naturalDuration 最大值（例如 GIF 轨道真实总时长）
    AnimationClip autoClip;
    auto a = std::make_shared<RecordingTimeline>(2.0);
    auto b = std::make_shared<RecordingTimeline>(3.5);
    autoClip.timelines.push_back(a);
    autoClip.timelines.push_back(b);
    autoClip.update(4.0); // 3.5 为有效时长，4.0 回卷到 0.5
    CHECK_NEAR(autoClip.timer, 0.5, 1e-12);
    CHECK_NEAR(a->durations.back(), 3.5, 1e-12);
}

TEST_CASE("animation/non-looping clip clamps timer to duration at end") {
    AnimationClip clip;
    clip.loop = false;
    clip.duration = 1.0;
    auto t = std::make_shared<RecordingTimeline>();
    clip.timelines.push_back(t);

    clip.update(5.0);
    CHECK_NEAR(clip.timer, 1.0, 1e-12);
    CHECK_NEAR(t->timers.back(), 1.0, 1e-12);
}

TEST_CASE("animation/CallbackTimeline fires callbacks in order and across loop wrap") {
    std::vector<double> fired;
    CallbackTimeline cb;
    cb.addCallback(0.8, [&]() { fired.push_back(0.8); });
    cb.addCallback(0.2, [&]() { fired.push_back(0.2); });
    cb.addCallback(0.5, [&]() { fired.push_back(0.5); }); // 乱序加入，内部按时间排序

    AnimationClip clip;
    clip.loop = true;
    clip.duration = 1.0;
    clip.timelines.push_back(std::make_shared<CallbackTimeline>(cb)); // 拷贝构造（复制 callbacks）

    clip.update(0.3); // 触发 0.2
    clip.update(0.55); // 累计 0.85，触发 0.5、0.8
    clip.update(0.4); // 累计 1.25 回卷到 0.25，触发下一圈 0.2

    std::vector<double> expected{0.2, 0.5, 0.8, 0.2};
    CHECK_TRUE(fired == expected);
}
