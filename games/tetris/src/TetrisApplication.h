#pragma once

#include <memory>

#include <SDL3/SDL_events.h>

#include "core/Application.h"

// 复刻 tetris_fixed（Python 修复版）main.py 的俄罗斯方块表现与界面层：
// 使用引擎 ecs::SceneManager 管理 Logo / 主菜单及玩法选择 / 时限输入 / 设置 / 帮助 / 单人合作局 / 对战局 场景，
// 规则全部由纯 C++ 的 tetris::TetrisCore / tetris::BattleJudge / tetris::SimClock 驱动，
// 按钮交互使用 UiPlugin 的 UiButtonComp + UiSystem；消行压实滑落与落块缩放使用 AnimationPlugin 的 TweenComp + TweenSystem（纯数据、无闭包）。
class TetrisApplication : public Application {
public:
    TetrisApplication();
    ~TetrisApplication() override;

    void init() override;
    void fixed_update(double deltaTime) override;
    void update(double deltaTime) override;
    void draw() override;

    // 由游戏自己的 SDL_AppEvent 显式转发（鼠标点击、按序按键事件、窗口缩放、关窗请求等）。
    void handleEvent(const SDL_Event& event);
    [[nodiscard]] bool quitRequested() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};
