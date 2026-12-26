//
// Created by XL0002 on 2026/9/18.
//

#include "AnimationClip.h"

#include <algorithm>

void AnimationClip::update(double dt) {
    double effectiveDuration = duration;
    if (effectiveDuration <= 0.0) {
        // 未显式配置时长时，从轨道自然时长推导（例如 GIF 所有帧 delay 之和）
        for (const auto& timeline : timelines) {
            if (timeline) {
                effectiveDuration = std::max(effectiveDuration, timeline->naturalDuration());
            }
        }
    }

    if (effectiveDuration <= 0.0) {
        // 无有效时长时禁止进入回卷 while（原先 duration=0 且 loop=true 会 timer-=0 死循环卡死）
        timer = 0.0;
        for (auto& timeline : timelines) {
            if (timeline) {
                timeline->updateValue(0.0, 0.0);
            }
        }
        return;
    }

    timer += dt;
    if (loop) {
        while (timer >= effectiveDuration) {
            timer -= effectiveDuration;
        }
    } else if (timer > effectiveDuration) {
        timer = effectiveDuration; // 非循环播完停在末帧，不再无限累加时间
    }

    for (auto& timeline : timelines) {
        if (timeline) {
            timeline->updateValue(timer, effectiveDuration);
        }
    }
}
