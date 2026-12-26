#pragma once

#include <string>

#include <SDL3/SDL_pixels.h>

// 最小文本标签组件：挂在带 Transform2DComp 的实体上，配合 TextLabelSystem 渲染为文本纹理精灵。
// 渲染位置/大小：默认按文字图片像素尺寸、以 Transform2DComp 世界坐标对应的位置为左上角绘制。
struct TextLabelComp {
    std::string text;
    std::string fontPath = "assets/font/1.ttf";
    int fontSize = 24;
    SDL_Color color{255, 255, 255, 255};
    int z_order = 0;
};
