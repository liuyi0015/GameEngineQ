//
// Created by abc17 on 2026/7/23.
//

#ifndef GAMEENGINEQ_ANIMATOR_H
#define GAMEENGINEQ_ANIMATOR_H

#include "ecs/MonoBehaviourSystem.h"

#include "AnimationClip.h"
#include "AnimationComponents.h"

// 关键帧/时间轨道动画系统：推进实体 AnimationFlag 中 currentIndex 指定的 AnimationClip。
// 不需要时间轴插值的逻辑可以直接写普通 System 或 MonoBehaviour，不必挂载本系统。
class AnimationSystem : public ecs::MonoBehaviourSystem<AnimationFlag> {
protected:
    void onStart() override;
    void onEnd() override;
    void onUpdate(double deltaTime) override;
    void onFixedUpdate(double deltaTime) override {}
    void onDraw() const override {}
};

#endif //GAMEENGINEQ_ANIMATOR_H
