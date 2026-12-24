#include "TestFramework.h"

#include "ecs/systems/anim/AnimationClip.h"

#include <memory>
#include <vector>

namespace {
    class RecordingTimeline final : public Timeline {
    public:
        void updateValue(const double timer, const double duration) override {
            timers.push_back(timer);
            durations.push_back(duration);
        }

        std::vector<double> timers;
        std::vector<double> durations;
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
