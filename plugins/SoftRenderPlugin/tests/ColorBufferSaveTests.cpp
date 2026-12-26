#include "TestFramework.h"

#include <cstdio>

#include "SDL3_image/SDL_image.h"
#include "renderer/soft-render/GpuSimulator.h"

namespace {
    void readPixel(SDL_Surface* surface, int x, int y, Uint8& r, Uint8& g, Uint8& b, Uint8& a) {
        const auto* row = static_cast<const Uint8*>(surface->pixels) + y * surface->pitch;
        const Uint32 pixel = *reinterpret_cast<const Uint32*>(row + x * 4);
        SDL_GetRGBA(pixel, SDL_GetPixelFormatDetails(surface->format), nullptr, &r, &g, &b, &a);
    }
}

TEST_CASE("graphics/ColorBuffer savePng writes lossless PNG pixels without window") {
    const std::string path = "colorbuffer_save_test_tmp.png";
    std::remove(path.c_str());

    ColorBuffer buffer(32, 32);
    buffer.clear({0.0f, 0.0f, 1.0f, 1.0f}); // 下半蓝
    for (int y = 0; y < 16; ++y) {
        for (int x = 0; x < 16; ++x) buffer.set(x, y, {1.0f, 0.0f, 0.0f, 1.0f});   // 左上红
        for (int x = 16; x < 32; ++x) buffer.set(x, y, {0.0f, 1.0f, 0.0f, 1.0f});  // 右上绿
    }

    CHECK_TRUE(buffer.savePng(path));

    SDL_Surface* loaded = IMG_Load(path.c_str());
    CHECK_TRUE(loaded != nullptr);
    CHECK_EQ(loaded->w, 32);
    CHECK_EQ(loaded->h, 32);

    Uint8 r = 0, g = 0, b = 0, a = 0;
    readPixel(loaded, 4, 4, r, g, b, a);
    CHECK_EQ(int(r), 255); CHECK_EQ(int(g), 0); CHECK_EQ(int(b), 0); CHECK_EQ(int(a), 255);
    readPixel(loaded, 28, 4, r, g, b, a);
    CHECK_EQ(int(r), 0); CHECK_EQ(int(g), 255); CHECK_EQ(int(b), 0); CHECK_EQ(int(a), 255);
    readPixel(loaded, 4, 28, r, g, b, a);
    CHECK_EQ(int(r), 0); CHECK_EQ(int(g), 0); CHECK_EQ(int(b), 255); CHECK_EQ(int(a), 255);

    SDL_DestroySurface(loaded);
    std::remove(path.c_str());
}

TEST_CASE("graphics/ColorBuffer savePng rejects invalid dimensions or directory") {
    ColorBuffer empty(0, 0);
    CHECK_FALSE(empty.savePng("colorbuffer_empty_should_not_exist.png"));

    ColorBuffer valid(4, 4);
    CHECK_FALSE(valid.savePng("nonexistent_dir_98765/out.png"));
}
