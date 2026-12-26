#ifndef GAMEENGINEQ_TEXTLABELSYSTEM_H
#define GAMEENGINEQ_TEXTLABELSYSTEM_H

#include <string>
#include <unordered_map>
#include <unordered_set>

#include <SDL3/SDL_surface.h>

#include "../../Entity.h"
#include "../../System.h"

struct TTF_Font;

// 把 TextLabelComp 显式转换为文本纹理并同步到实体上的 Drawable2DFlag（供 SdlGpuRenderSystem / Render2DPass 绘制）。
// 用户通过 ecs::ExecutionOrders.update_order 自行决定本系统在其他逻辑系统中的先后顺序（例如放在计分逻辑之后运行）。
// 字体按 (fontPath, fontSize) 缓存；只有 text/font/size/color 变化时才重新渲染文字，不做每帧盲重绘。
class TextLabelSystem final : public ecs::System {
public:
    TextLabelSystem() = default;
    ~TextLabelSystem() override;

    void update(double deltaTime) override;
    void end() override;

private:
    struct LabelState {
        SDL_Surface* surface = nullptr; // 本系统拥有的已渲染文字 Surface，交给 Render2DPass 采样其像素
        std::string lastText;
        std::string fontPath;
        int fontSize = 0;
        SDL_Color color{0, 0, 0, 0};
    };

    std::unordered_map<std::string, TTF_Font*> fonts;
    std::unordered_set<std::string> failedFonts;
    std::unordered_map<Entity, LabelState> states;

    TTF_Font* getFont(const std::string& path, int size);
    void clearResources();
};

#endif // GAMEENGINEQ_TEXTLABELSYSTEM_H
