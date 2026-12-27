#ifndef GAMEENGINEQ_UI_INPUT_H
#define GAMEENGINEQ_UI_INPUT_H

#include <SDL3/SDL_events.h>

// UI 鼠标输入缓冲：由 UiSystem 持有，外部通过 UiSystem::input() 拿引用喂 SDL 事件。
// 键盘按键不在这里管，继续使用引擎 InputState 或游戏自己的键盘帧结构。
class UiInput {
public:
    void handleEvent(const SDL_Event& event);
    // 清掉单帧瞬时状态（leftPressedThisFrame / leftReleasedThisFrame / right* / wheelDeltaY），由 UiSystem 帧末调用
    void endFrame();

    float mouseX = 0.0f;        // 窗口像素坐标
    float mouseY = 0.0f;
    bool mouseInside = true;
    bool leftDown = false;      // 物理按住状态

    bool leftPressedThisFrame = false;
    bool leftReleasedThisFrame = false;
    bool rightPressedThisFrame = false;
    bool rightReleasedThisFrame = false;
    float wheelDeltaY = 0.0f;   // 本帧累计滚轮 y（SDL 定义：向上滚为正）
};

#endif // GAMEENGINEQ_UI_INPUT_H
