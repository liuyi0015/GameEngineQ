#ifndef GAMEENGINEQ_INPUTSTATE_H
#define GAMEENGINEQ_INPUTSTATE_H

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_scancode.h>

// 最小键盘状态查询：按物理扫描码（SDL_Scancode，不受大小写/输入法影响）跟踪按键状态。
// 调用时机完全显式（写在游戏自己的 SDL 回调入口里，无引擎内部隐藏定时）：
//   SDL_AppEvent    中：InputState::handleEvent(event);
//   SDL_AppIterate  末尾（本帧逻辑与绘制都用完 pressed/released 之后）：InputState::endFrame();
// 长按连发（如俄罗斯方块 80ms 重复移动）由游戏逻辑读取 isDown 后用自己的 dt 计时器实现，不依赖系统 repeat 间隔。
class InputState {
public:
    static void handleEvent(const SDL_Event& event);
    static void endFrame();   // 清除本帧的 pressed / released 瞬时状态（保留按住状态）
    static void clear();      // 清空全部状态（失焦或重开时使用）

    static bool isDown(SDL_Scancode scancode);      // 当前是否按住
    static bool isPressed(SDL_Scancode scancode);   // 本帧是否刚按下（不含键盘系统自动 repeat）
    static bool isReleased(SDL_Scancode scancode);  // 本帧是否刚松开
};

#endif // GAMEENGINEQ_INPUTSTATE_H
