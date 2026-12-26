#include "FrameTimeline.h"

#include <SDL3_image/SDL_image.h>

#include "core/ResourceManager.hpp"

FrameTimeline::FrameTimeline(std::string animId, TargetResolver targetResolver)
    : resolver(std::move(targetResolver)) {
    IMG_Animation* anim = ResourceManager::getInstance().getCache<IMG_Animation*>().get(animId);
    if (anim == nullptr || anim->frames == nullptr || anim->delays == nullptr) {
        return; // 缓存未命中或数据不完整：保持空轨道，update 安全跳过
    }

    double time = 0.0;
    for (int i = 0; i < anim->count; ++i) {
        // GIF 单帧 delay 可能为 0（不规范导出），兜底最小 0.1s 避免零间隔堆叠
        const double frameDuration = anim->delays[i] > 0 ? static_cast<double>(anim->delays[i]) / 1000.0 : 0.1;
        frames.emplace_back(time, anim->frames[i]);
        time += frameDuration;
    }
    m_duration = time;
}

FrameTimeline::FrameTimeline(std::string animId, SDL_Surface** fixedTarget)
    : FrameTimeline(std::move(animId), TargetResolver([fixedTarget]() -> SDL_Surface** { return fixedTarget; })) {
}

void FrameTimeline::updateValue(double timer, double duration) {
    (void)duration;
    if (frames.empty() || !resolver) {
        return;
    }
    SDL_Surface** target = resolver();
    if (target == nullptr) {
        return; // 目标组件已被移除或替换，安全跳过本次写入
    }

    // 找最后一个起始时间 <= timer 的帧（播放当前区间帧，不提前跳下一帧）；超过末尾则保持最后一帧。
    std::size_t index = 0;
    while (index + 1 < frames.size() && frames[index + 1].first <= timer) {
        ++index;
    }
    if (frames[index].second != nullptr) {
        *target = frames[index].second;
    }
}
