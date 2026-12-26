//
// 帧序列轨道：从通用类型缓存 ResourceManager::getCache<IMG_Animation*>() 取动画帧序列（如 GIF），
// 按时间选出当前帧，把帧对应的 SDL_Surface* 写入目标字段。
// 通过 SurfaceTargetResolver 在每次写帧前现查目标字段地址，避免长期持有组件内部地址导致悬空写。
//

#ifndef GAMEENGINEQ_FRAMEANIMATOR_H
#define GAMEENGINEQ_FRAMEANIMATOR_H
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include <SDL3/SDL_surface.h>

#include "Timeline.h"

class FrameTimeline : public Timeline {
public:
    // 每次更新时返回当前有效的“surface 指针变量的地址”；返回 nullptr 表示目标暂时不存在（跳过写入）。
    using TargetResolver = std::function<SDL_Surface**()>;

private:
    std::vector<std::pair<double, SDL_Surface*>> frames; // first 为该帧起始时间（秒）
    TargetResolver resolver;
    double m_duration = 0.0; // 全部帧 delay 累计的真实总时长（秒）

public:
    explicit FrameTimeline(std::string animId, TargetResolver targetResolver);
    // 兼容旧用法：直接绑定固定变量地址（仅当该变量生命周期与地址全程不变时使用）
    explicit FrameTimeline(std::string animId, SDL_Surface** fixedTarget);

    double durationSeconds() const { return m_duration; }
    double naturalDuration() const override { return m_duration; }
    void updateValue(double timer, double duration) override;
};

#endif //GAMEENGINEQ_FRAMEANIMATOR_H
