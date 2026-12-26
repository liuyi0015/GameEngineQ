//
// Created by abc17 on 2026/7/23.
//

#include "AnimationSystem.h"

#include "ecs/Util.h"

void AnimationSystem::onStart() {
}

void AnimationSystem::onEnd() {
}

void AnimationSystem::onUpdate(double deltaTime) {
    auto* animationFlag = ecs::getComponentPtr<AnimationFlag>(scene, curEntity);
    if (animationFlag == nullptr || !animationFlag->playing || animationFlag->anims.empty()) {
        return;
    }
    if (animationFlag->currentIndex < 0 ||
        animationFlag->currentIndex >= static_cast<int>(animationFlag->anims.size())) {
        return; // 显式状态越界：安全跳过，不擅自回退或崩溃
    }
    animationFlag->anims[animationFlag->currentIndex].update(deltaTime);
}
