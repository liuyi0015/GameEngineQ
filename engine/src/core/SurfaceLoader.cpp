#include "SurfaceLoader.h"

#include <cmath>

#include <SDL3/SDL.h>
#include <SDL3/SDL_pixels.h>
#include <SDL3_image/SDL_image.h>

namespace surfaceutil {

    SDL_Surface* loadImageSurfaceRGBA(const std::string& path, int maxSide,
                                      float* outOrigW, float* outOrigH) {
        SDL_Surface* raw = IMG_Load(path.c_str());
        if (raw == nullptr) {
            return nullptr;
        }
        const float origW = static_cast<float>(raw->w);
        const float origH = static_cast<float>(raw->h);
        if (outOrigW != nullptr) *outOrigW = origW;
        if (outOrigH != nullptr) *outOrigH = origH;

        SDL_Surface* work = raw;
        const float maxDim = std::max(origW, origH);
        if (maxSide > 0 && maxDim > static_cast<float>(maxSide)) {
            const float k = static_cast<float>(maxSide) / maxDim;
            const int nw = std::max(1, static_cast<int>(std::lround(origW * k)));
            const int nh = std::max(1, static_cast<int>(std::lround(origH * k)));
            SDL_Surface* scaled = SDL_ScaleSurface(work, nw, nh, SDL_SCALEMODE_LINEAR);
            SDL_DestroySurface(work);
            work = scaled;
            if (work == nullptr) {
                return nullptr;
            }
        }

        SDL_Surface* rgba = SDL_ConvertSurface(work, SDL_PIXELFORMAT_RGBA32);
        SDL_DestroySurface(work); // 中间 surface 在本函数内立即释放，只有返回给调用方的 rgba 归调用方释放
        return rgba;
    }

    SDL_Surface* renderTextSurfaceWhite(TTF_Font* font, const std::string& text, int wrapWidth) {
        if (font == nullptr) return nullptr;
        const SDL_Color white{255, 255, 255, 255};
        if (text.empty()) {
            SDL_Surface* s = SDL_CreateSurface(1, 1, SDL_PIXELFORMAT_RGBA32);
            if (s != nullptr) {
                SDL_FillSurfaceRect(s, nullptr, SDL_MapSurfaceRGBA(s, 255, 255, 255, 0));
            }
            return s;
        }
        if (wrapWidth > 0) {
            return TTF_RenderText_Blended_Wrapped(font, text.c_str(), text.size(), white, wrapWidth);
        }
        return TTF_RenderText_Blended(font, text.c_str(), text.size(), white);
    }

} // namespace surfaceutil
