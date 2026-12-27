#ifndef GAMEENGINEQ_UI_COMPONENTS_H
#define GAMEENGINEQ_UI_COMPONENTS_H

#include <string>

#include <glm/vec4.hpp>

// 2D UI 基础组件（逻辑坐标系：左上角为原点，单位像素；逻辑宽高由 UiSystem 构造参数指定）。
// 纯 ECS 数据驱动：UiSystem 每帧刷新 hovered/pressed/clicked 等状态字段，业务系统在 update_order 更大的位置读取。
// 不使用回调闭包、不发延迟事件，点击顺序完全由显式系统顺序决定。

struct UiRect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;

    bool contains(float px, float py) const {
        return px >= x && px <= x + w && py >= y && py <= y + h;
    }
};

struct UiButtonComp {
    UiRect rect;                          // 命中矩形（逻辑坐标），由创建方维护与实体视觉位置一致
    std::string group;                    // 分组标识（如 "main" / "bar" / "option"），配合 userId 分发业务动作
    int userId = -1;                      // 组内序号（如选项下标、底栏下标、历史 historyIndex）

    glm::vec4 normalColor{1.0f, 1.0f, 1.0f, 1.0f};
    glm::vec4 hoverColor{0.85f, 0.95f, 1.0f, 1.0f};
    glm::vec4 pressedColor{0.65f, 0.85f, 1.0f, 1.0f};

    int layer = 0;                        // 命中层级：数值大的按钮优先响应悬停与点击（同层比 Drawable2DFlag.z_order）
    bool enabled = true;
    bool syncVisualColor = true;          // true 时自动把当前状态颜色写入实体材质 2d_tint 的 frag_params 前 4 项

    // 以下字段由 UiSystem::update 每帧重写，业务代码只读
    bool hovered = false;                 // 本按钮是鼠标下最高层按钮（同层重叠只有最上层为 true）
    bool pressed = false;                 // 左键仍按住且起点在本按钮 rect 内
    bool clicked = false;                 // 本帧完成一次有效点击（按下与松开都在本按钮 rect 内且为最高层目标）
};

struct UiScrollViewComp {
    UiRect viewport;                      // 可视区域（逻辑坐标）
    float contentHeight = 0.0f;           // 内容总高度（由内容布局方写入）
    float scrollOffset = 0.0f;            // 当前滚动偏移（[0, maxScroll()]），由 UiSystem 按滚轮推进
    float wheelStep = 70.0f;              // 每单位滚轮滚动的像素步长

    bool enabled = true;
    bool hovered = false;                 // UiSystem 刷新：鼠标是否在 viewport 内
    bool scrolledThisFrame = false;       // UiSystem 刷新：本帧是否因滚轮改变了 offset

    float maxScroll() const {
        return contentHeight > viewport.h ? contentHeight - viewport.h : 0.0f;
    }

    float clampOffset(float v) const {
        const float m = maxScroll();
        return v < 0.0f ? 0.0f : (v > m ? m : v);
    }

    // 计算相对内容顶部偏移 topInContent、高 height 的子项在视口中的可见裁剪区（供 srcrect / 顶点 UV 裁剪）。
    // 返回 false 表示完全在视口外（应跳过绘制）；true 时输出屏幕逻辑 y、可见高度与源 surface 起始像素偏移 srcY。
    bool computeVisibleClip(float topInContent, float height,
                            float& outScreenY, float& outVisibleH, float& outSrcY) const {
        const float rowScreenY = viewport.y + topInContent - scrollOffset;
        const float clipTop = rowScreenY > viewport.y ? rowScreenY : viewport.y;
        const float rowBottom = rowScreenY + height;
        const float viewBottom = viewport.y + viewport.h;
        const float clipBottom = rowBottom < viewBottom ? rowBottom : viewBottom;
        if (clipBottom <= clipTop) return false;
        outScreenY = clipTop;
        outVisibleH = clipBottom - clipTop;
        outSrcY = clipTop - rowScreenY;
        return true;
    }
};

// 模态阻挡层：挂在面板/弹窗背景实体上（Enabled 生效时）。
// 场景中只要存在启用的 UiModalBlockerComp，UiSystem 只响应 layer >= 最高模态层 layer 的按钮。
struct UiModalBlockerComp {
    int layer = 10;
};

#endif // GAMEENGINEQ_UI_COMPONENTS_H
