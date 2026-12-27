#ifndef GAMEENGINEQ_UI_SYSTEM_H
#define GAMEENGINEQ_UI_SYSTEM_H

#include <optional>
#include <vector>

#include <glm/vec2.hpp>
#include <SDL3/SDL_video.h>

#include "ecs/Entity.h"
#include "ecs/System.h"
#include "UiInput.h"

// 2D UI 系统：每帧刷新场景中的 UiButtonComp 与 UiScrollViewComp。
// 使用方式：
//   1) 创建后设 uiSystem.scene = &scene（或用 ecs::addSystem 注册进场景，用 ExecutionOrders.update_order 排顺序）；
//   2) 在 SDL_AppEvent / Application::handleEvent 中调 uiSystem.input().handleEvent(event)；
//   3) 业务系统在 UiSystem 之后运行（或手动先调 uiSystem.update(dt)），直接读 UiButtonComp::clicked 或
//      clickedEntities() 处理当帧点击。UiSystem 结束时自动清空 input() 的瞬时状态。
class UiSystem final : public ecs::System {
public:
    explicit UiSystem(float logicalWidth = 1920.0f, float logicalHeight = 1080.0f,
                      SDL_Window* window = nullptr);

    UiInput& input() { return inputState; }
    const UiInput& input() const { return inputState; }

    float logicalWidth;
    float logicalHeight;
    SDL_Window* window = nullptr; // 为空时尝试从 ApplicationContext 的 "window" 读取；仍失败则按 1:1 逻辑尺寸换算

    void update(double deltaTime) override;

    glm::vec2 windowToLogical(float wx, float wy) const;

    // 本帧完成有效点击的按钮实体列表（按命中优先级从最高到最低排序；每次 update 开头清空重算）
    const std::vector<Entity>& clickedEntities() const { return clickedEntities_; }
    std::optional<Entity> hoveredButton() const { return hoveredButton_; }
    // 鼠标当前是否位于任意可交互按钮、滚动视口或启用的模态背景内（供游戏逻辑判断“点空白处继续剧情”防穿透）
    bool isPointerOverUi() const { return pointerOverUi_; }

private:
    UiInput inputState;
    std::vector<Entity> clickedEntities_;
    std::optional<Entity> hoveredButton_;
    std::optional<Entity> pressedEntity_;
    float pressX_ = 0.0f, pressY_ = 0.0f;
    bool pointerOverUi_ = false;
};

#endif // GAMEENGINEQ_UI_SYSTEM_H
