#pragma once

#include <string>
#include "../../Config.h"

#include <SDL3/SDL_pixels.h>

// 最小文本标签组件：挂在带 Transform2DComp 的实体上，配合 TextLabelSystem 渲染为文本纹理精灵。
// 渲染位置/大小：默认按文字图片像素尺寸、以 Transform2DComp 世界坐标对应的位置为左上角绘制。
// wrapWidth > 0 时使用 TTF_RenderText_Blended_Wrapped 按像素宽度自动换行；0（默认）不换行。
struct TextLabelComp {
    std::string text;
    std::string fontPath = engine::config::kDefaultFontPath;
    int fontSize = engine::config::kDefaultFontSize;
    SDL_Color color{255, 255, 255, 255};
    int z_order = 0;
    int wrapWidth = 0; // 换行像素宽度（<=0 不换行），放在末尾保持既有 5 字段聚合初始化兼容
};
