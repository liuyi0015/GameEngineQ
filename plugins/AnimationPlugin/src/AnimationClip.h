//
// Created by XL0002 on 2026/9/18.
//

#ifndef GAMEENGINEQ_ANIMATIONCLIP_H
#define GAMEENGINEQ_ANIMATIONCLIP_H
#include <memory>
#include <vector>

#include "Timeline.h"

class AnimationClip {
public:
    bool loop = true;
    // 片段时长（秒）。<=0 时自动取各轨道 naturalDuration() 的最大值（例如 GIF 轨道真实总时长）。
    double duration = 0;
    double timer = 0;
    // 用 shared_ptr 托管多态 Timeline 子类，避免对象切片与泄漏
    std::vector<std::shared_ptr<Timeline>> timelines;

    void update(double dt);
};

#endif //GAMEENGINEQ_ANIMATIONCLIP_H
