#ifndef GAMEENGINEQ_SURFACE_LOADER_H
#define GAMEENGINEQ_SURFACE_LOADER_H

#include <string>

#include <SDL3/SDL_surface.h>
#include <SDL3_ttf/SDL_ttf.h>

// 通用 Surface 加载/文本光栅化纯函数工具。
// 【所有权约定（手动释放）】本文件创建的每一个返回 surface 都是新分配的裸指针，调用方获得所有权，
// 必须在使用完毕后由调用方所在文件手动调用 SDL_DestroySurface 释放；本文件不持有、不缓存、不自动回收这些返回值。
namespace surfaceutil {

    // 加载图片并统一转换为 SDL_PIXELFORMAT_RGBA32；maxSide > 0 时若原图最长边超过 maxSide 则等比缩小一次。
    // outOrigW / outOrigH（可空）返回缩放前的原始像素宽高（供 srcrect 归一化 UV 计算）。
    // 失败返回 nullptr；成功返回的 surface 由调用方负责 SDL_DestroySurface。
    SDL_Surface* loadImageSurfaceRGBA(const std::string& path, int maxSide = 0,
                                      float* outOrigW = nullptr, float* outOrigH = nullptr);

    // 把文字渲染成白色 RGBA surface（供实体 2d_tint 材质乘色使用，换色/透明度不重画文字）。
    // wrapWidth > 0 时自动换行；text 为空时返回 1x1 全透明 surface。
    // 成功返回新 surface（调用方负责 SDL_DestroySurface），失败返回 nullptr。
    SDL_Surface* renderTextSurfaceWhite(TTF_Font* font, const std::string& text, int wrapWidth = 0);

} // namespace surfaceutil

#endif // GAMEENGINEQ_SURFACE_LOADER_H
