#include "UiSystem.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <tuple>
#include <vector>

#include "UiComponents.h"
#include "core/Context.hpp"
#include "ecs/BaseComponents.h"
#include "ecs/Util.h"
#include "ecs/comps/RenderComponents.h"

namespace {
    bool isEntityEnabled(ecs::Scene* scene, Entity e) {
        const auto* en = ecs::getComponentPtr<ecs::Enabled>(scene, e);
        return en == nullptr || en->value;
    }

    void syncButtonColor(ecs::Scene* scene, Entity e, UiButtonComp& btn) {
        if (!btn.syncVisualColor) return;
        auto* d = ecs::getComponentPtr<Drawable2DFlag>(scene, e);
        if (d == nullptr) return;
        const glm::vec4& c = btn.pressed ? btn.pressedColor : (btn.hovered ? btn.hoverColor : btn.normalColor);
        auto& map = d->material.passRecipeMap;
        std::array<float, 16> params{1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
        if (const auto it = map.find("frag_params"); it != map.end()) {
            if (const auto* existing = std::any_cast<std::array<float, 16>>(&it->second)) {
                params = *existing;
            }
        }
        params[0] = c.r; params[1] = c.g; params[2] = c.b; params[3] = c.a;
        map["frag_params"] = params;
    }
}

UiSystem::UiSystem(float lw, float lh, SDL_Window* win)
    : logicalWidth(lw), logicalHeight(lh), window(win) {
}

glm::vec2 UiSystem::windowToLogical(float wx, float wy) const {
    float winW = logicalWidth, winH = logicalHeight;
    SDL_Window* win = window;
    if (win == nullptr) {
        try {
            win = ApplicationContext::getInstance().get<SDL_Window*>("window");
        } catch (const std::exception&) {
            win = nullptr;
        }
    }
    if (win != nullptr) {
        int ww = 0, wh = 0;
        SDL_GetWindowSize(win, &ww, &wh);
        if (ww > 0 && wh > 0) {
            winW = static_cast<float>(ww);
            winH = static_cast<float>(wh);
        }
    }
    if (winW <= 0.0f) winW = 1.0f;
    if (winH <= 0.0f) winH = 1.0f;
    return glm::vec2(wx * logicalWidth / winW, wy * logicalHeight / winH);
}

void UiSystem::update(double deltaTime) {
    (void)deltaTime;
    clickedEntities_.clear();
    hoveredButton_.reset();
    pointerOverUi_ = false;

    if (scene == nullptr) {
        inputState.endFrame();
        return;
    }

    // 若正在跟踪的按下实体已被销毁，清掉按下记录（防悬空 id）
    if (pressedEntity_.has_value() && !ecs::isEntityAlive(scene, *pressedEntity_)) {
        pressedEntity_.reset();
    }

    const glm::vec2 lm = windowToLogical(inputState.mouseX, inputState.mouseY);
    const float lx = lm.x, ly = lm.y;

    // 先重置所有按钮瞬态（包括被禁用的按钮，保证禁用后 hovered/pressed 不残留 true）
    const auto allBtnEntities = ecs::getEntities<UiButtonComp>(scene);
    for (const Entity e : allBtnEntities) {
        auto* btn = ecs::getComponentPtr<UiButtonComp>(scene, e);
        if (btn != nullptr) {
            btn->hovered = false;
            btn->pressed = false;
            btn->clicked = false;
        }
    }

    // 最高激活模态层：存在时只有 layer >= maxModalLayer 的按钮参与交互
    std::optional<int> maxModalLayer;
    for (const Entity e : ecs::getEntities<UiModalBlockerComp>(scene)) {
        const auto* mb = ecs::getComponentPtr<UiModalBlockerComp>(scene, e);
        if (mb == nullptr || !isEntityEnabled(scene, e)) continue;
        if (!maxModalLayer.has_value() || mb->layer > *maxModalLayer) maxModalLayer = mb->layer;
    }

    // 找当前鼠标下最高层可交互按钮：layer 越大越优先，其次 Drawable2DFlag.z_order 大者优先
    std::tuple<long long, long long, long long> bestKey{-2147483648LL, -2147483648LL, -2147483648LL};
    for (const Entity e : allBtnEntities) {
        auto* btn = ecs::getComponentPtr<UiButtonComp>(scene, e);
        if (btn == nullptr || !btn->enabled || !isEntityEnabled(scene, e)) continue;
        if (maxModalLayer.has_value() && btn->layer < *maxModalLayer) continue;
        if (!btn->rect.contains(lx, ly)) continue;

        int zOrder = 0;
        if (const auto* d = ecs::getComponentPtr<Drawable2DFlag>(scene, e)) zOrder = d->z_order;
        const auto key = std::make_tuple(btn->layer, zOrder, static_cast<long long>(e));
        if (key > bestKey) {
            bestKey = key;
            hoveredButton_ = e;
        }
    }

    // 鼠标左键按下：记录起点与按下时命中的按钮
    if (inputState.leftPressedThisFrame) {
        pressX_ = lx;
        pressY_ = ly;
        pressedEntity_ = hoveredButton_;
    }

    // 鼠标左键松开：按下与松开都在同一最高层按钮内才构成 clicked
    if (inputState.leftReleasedThisFrame) {
        if (pressedEntity_.has_value() && hoveredButton_.has_value() &&
            *pressedEntity_ == *hoveredButton_ && ecs::isEntityAlive(scene, *pressedEntity_)) {
            auto* btn = ecs::getComponentPtr<UiButtonComp>(scene, *pressedEntity_);
            if (btn != nullptr && btn->enabled && isEntityEnabled(scene, *pressedEntity_) &&
                btn->rect.contains(lx, ly) && btn->rect.contains(pressX_, pressY_)) {
                btn->clicked = true;
                clickedEntities_.push_back(*pressedEntity_);
            }
        }
        pressedEntity_.reset();
    }

    // 同步每个按钮的 hovered / pressed / 背景颜色
    for (const Entity e : allBtnEntities) {
        auto* btn = ecs::getComponentPtr<UiButtonComp>(scene, e);
        if (btn == nullptr) continue;
        btn->hovered = (hoveredButton_.has_value() && *hoveredButton_ == e);
        btn->pressed = (btn->hovered && pressedEntity_.has_value() &&
                        *pressedEntity_ == e && inputState.leftDown);
        syncButtonColor(scene, e, *btn);
    }

    // 滚动视图：视口内滚轮滚动 + 范围夹取
    for (const Entity e : ecs::getEntities<UiScrollViewComp>(scene)) {
        auto* sv = ecs::getComponentPtr<UiScrollViewComp>(scene, e);
        if (sv == nullptr || !sv->enabled || !isEntityEnabled(scene, e)) continue;
        sv->hovered = sv->viewport.contains(lx, ly);
        sv->scrollOffset = sv->clampOffset(sv->scrollOffset);
        sv->scrolledThisFrame = false;
        if (sv->hovered && inputState.wheelDeltaY != 0.0f) {
            const float before = sv->scrollOffset;
            sv->scrollOffset = sv->clampOffset(sv->scrollOffset - inputState.wheelDeltaY * sv->wheelStep);
            sv->scrolledThisFrame = std::fabs(sv->scrollOffset - before) > 0.0001f;
        }
        if (sv->hovered) pointerOverUi_ = true;
    }

    // 指针是否落在 UI 或模态背景上（供外部游戏逻辑做防穿透判断）
    if (hoveredButton_.has_value()) pointerOverUi_ = true;
    for (const Entity e : ecs::getEntities<UiModalBlockerComp>(scene)) {
        if (!isEntityEnabled(scene, e)) continue;
        const auto* mb = ecs::getComponentPtr<UiModalBlockerComp>(scene, e);
        // 模态背景若带 UiButtonComp 则用其 rect 判断，否则只按层级限制按钮（不强制吃指针）
        if (mb != nullptr) {
            const auto* btn = ecs::getComponentPtr<UiButtonComp>(scene, e);
            if (btn != nullptr && btn->rect.contains(lx, ly)) pointerOverUi_ = true;
        }
    }

    inputState.endFrame();
}
