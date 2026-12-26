//
// 动画组件：挂在实体上的播放状态。所有字段显式可读可写，由 AnimationSystem 推进。
//

#ifndef GAMEENGINE_ANIMATIONCOMPONENTS_H
#define GAMEENGINE_ANIMATIONCOMPONENTS_H
#include <vector>

#include "AnimationClip.h"

struct AnimationFlag {
    std::vector<AnimationClip> anims;
    int currentIndex = 0;   // 当前播放 anims 的下标（越界时系统安全跳过，不崩溃）
    bool playing = true;    // false 时暂停推进（保留当前帧画面）
};

#endif //GAMEENGINE_ANIMATIONCOMPONENTS_H
