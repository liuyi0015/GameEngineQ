#include "TestFramework.h"

#include <cmath>
#include <memory>

#include <glm/vec2.hpp>

#include "AnimationClip.h"
#include "Easing.h"
#include "ValueTimeline.h"

namespace {
    bool near(float a, float b, float eps = 1e-4f) {
        return std::fabs(a - b) <= eps;
    }
}

TEST_CASE("anim/easing ease-out curves start fast and end slow with exact endpoints") {
    CHECK_TRUE(near(anim::easeOutQuad(0.0f), 0.0f));
    CHECK_TRUE(near(anim::easeOutQuad(1.0f), 1.0f));
    CHECK_TRUE(near(anim::easeOutCubic(0.0f), 0.0f));
    CHECK_TRUE(near(anim::easeOutCubic(1.0f), 1.0f));
    CHECK_TRUE(near(anim::easeOutCubic(0.5f), 0.875f));

    // 越界输入截断到 [0,1]
    CHECK_TRUE(near(anim::easeOutQuad(-2.0f), 0.0f));
    CHECK_TRUE(near(anim::easeOutQuad(5.0f), 1.0f));
    CHECK_TRUE(near(anim::easeOutCubic(-0.1f), 0.0f));
    CHECK_TRUE(near(anim::easeOutCubic(2.0f), 1.0f));

    // 先快后慢：前半程平均速度显著大于后半程平均速度，且前半程完成比例超过 50%
    CHECK_TRUE(anim::easeOutQuad(0.25f) > 0.25f);
    CHECK_TRUE(anim::easeOutCubic(0.25f) > 0.25f);
    const float firstHalfCubic = anim::easeOutCubic(0.5f) - anim::easeOutCubic(0.0f);
    const float secondHalfCubic = anim::easeOutCubic(1.0f) - anim::easeOutCubic(0.5f);
    CHECK_TRUE(firstHalfCubic > secondHalfCubic * 3.0f);

    // 单调不减
    float prev = -1.0f;
    for (int i = 0; i <= 100; ++i) {
        const float v = anim::easeOutQuad(static_cast<float>(i) / 100.0f);
        CHECK_TRUE(v >= prev);
        prev = v;
    }
}

TEST_CASE("anim/ValueTimeline float track integrates with AnimationClip natural duration and ease") {
    float value = 0.0f;
    AnimationClip clip;
    clip.loop = false;
    clip.duration = 0.0; // 自动从轨道 naturalDuration 推导（2.0s）
    clip.timelines.push_back(std::make_shared<ValueTimeline<float>>(
        10.0f, 30.0f, 2.0,
        [&value](const float& v) { value = v; },
        anim::easeOutCubic));

    clip.update(1.0); // 半程：easeOutCubic(0.5)=0.875 -> 10 + 20*0.875 = 27.5
    CHECK_TRUE(near(value, 27.5f));

    clip.update(5.0); // 非循环超过总时长停在精确终值
    CHECK_TRUE(near(value, 30.0f));
    CHECK_TRUE(near(static_cast<float>(clip.timer), 2.0f));
}

TEST_CASE("anim/ValueTimeline supports custom linear ease, vec2 tracks and independent track durations") {
    float fval = 0.0f;
    glm::vec2 pos(0.0f);
    AnimationClip clip;
    clip.loop = false;
    // clip 总长 4s，但 float 轨道自带 1s 时长 -> 1s 时就应已到达终值
    clip.duration = 4.0;
    clip.timelines.push_back(std::make_shared<ValueTimeline<float>>(
        0.0f, 100.0f, 1.0,
        [&fval](const float& v) { fval = v; },
        anim::linear));
    clip.timelines.push_back(std::make_shared<ValueTimeline<glm::vec2>>(
        glm::vec2(0.0f, 0.0f), glm::vec2(10.0f, 20.0f), 4.0,
        [&pos](const glm::vec2& v) { pos = v; },
        anim::linear));

    clip.update(0.5);
    CHECK_TRUE(near(fval, 50.0f));
    CHECK_TRUE(near(pos.x, 1.25f) && near(pos.y, 2.5f));

    clip.update(0.5); // 1s：自带 1s 时长的 float 轨道已到 100，4s 的 vec2 走 1/4
    CHECK_TRUE(near(fval, 100.0f));
    CHECK_TRUE(near(pos.x, 2.5f) && near(pos.y, 5.0f));
}
