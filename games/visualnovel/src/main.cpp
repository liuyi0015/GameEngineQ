#define SDL_MAIN_USE_CALLBACKS 1

#include <iostream>
#include <memory>

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3_image/SDL_image.h>
#include <SDL3_ttf/SDL_ttf.h>

#include "VnApplication.h"
#include "Config.h"
#include "core/AudioPlayer.h"
#include "core/Context.hpp"
#include "core/EventBus.h"
#include "input/InputMapping.h"
#include "input/InputState.h"

#if _WIN32
#include <windows.h>
#endif

namespace {
    Uint64 lastTick = 0;
    double frameTimeAccumulator = 0.0;
}

SDL_AppResult SDLCALL SDL_AppInit(void** appstate, int argc, char* argv[]) {
    (void)argc;
    (void)argv;
    *appstate = nullptr;
#if _WIN32
    SetConsoleOutputCP(65001);
#endif

    ApplicationContext::getInstance().set<int>("vsync", vncfg::VSYNC); // 原作 conf.lua renderer.vsync = 0

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_AUDIO)) {
        std::cerr << "SDL_Init 失败: " << SDL_GetError() << "，尝试 dummy 无头视频驱动..." << std::endl;
        SDL_Quit();
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
            std::cerr << "无头模式 SDL_Init 仍失败: " << SDL_GetError() << std::endl;
            return SDL_APP_FAILURE;
        }
    }
    if (!TTF_Init()) {
        std::cerr << "TTF_Init 失败: " << SDL_GetError() << std::endl;
        return SDL_APP_FAILURE;
    }
    AudioPlayer::init();

    // 与原作 conf.lua 逻辑比例一致的窗口：1200x675（16:9，与 1920x1080 逻辑分辨率等比无拉伸变形）
    constexpr int winW = vncfg::WINDOW_WIDTH, winH = vncfg::WINDOW_HEIGHT;
    SDL_Window* window = SDL_CreateWindow(vncfg::WINDOW_TITLE, winW, winH, SDL_WINDOW_RESIZABLE);
    if (!window) {
        std::cerr << "创建窗口失败: " << SDL_GetError() << "，尝试 dummy 驱动..." << std::endl;
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        if (SDL_InitSubSystem(SDL_INIT_VIDEO)) {
            window = SDL_CreateWindow(vncfg::WINDOW_TITLE, winW, winH, 0);
        }
        if (!window) {
            std::cerr << "无头窗口仍创建失败: " << SDL_GetError() << std::endl;
            return SDL_APP_FAILURE;
        }
    }
    SDL_Surface* icon = IMG_Load(vncfg::WINDOW_ICON);
    if (icon != nullptr) {
        SDL_SetWindowIcon(window, icon);
        SDL_DestroySurface(icon);
    }
    ApplicationContext::getInstance().set<SDL_Window*>("window", window);

    auto app = std::make_unique<VnApplication>();
    ApplicationContext::getInstance().set<Application*>("app", app.get());
    try {
        app->init();
    } catch (const std::exception& e) {
        ApplicationContext::getInstance().set<Application*>("app", nullptr);
        std::cerr << "VnApplication init 失败: " << e.what() << std::endl;
        return SDL_APP_FAILURE;
    }

    *appstate = app.release();
    lastTick = SDL_GetTicks();
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDLCALL SDL_AppEvent(void* appstate, SDL_Event* event) {
    if (!event) return SDL_APP_CONTINUE;
    if (event->type == SDL_EVENT_QUIT) {
        return SDL_APP_SUCCESS;
    }
    InputMapping::handleInput(*event);
    InputState::handleEvent(*event);
    auto* app = static_cast<VnApplication*>(appstate);
    if (app) app->handleEvent(*event);
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDLCALL SDL_AppIterate(void* appstate) {
    auto* app = static_cast<VnApplication*>(appstate);
    if (!app) return SDL_APP_SUCCESS;

    EventBus::getInstance().consumeEvents();
    const Uint64 now = SDL_GetTicks();
    double deltaTime = static_cast<double>(now - lastTick) / 1000.0;
    lastTick = now;
    if (deltaTime > vncfg::MAX_FRAME_DT) deltaTime = vncfg::MAX_FRAME_DT;
    if (deltaTime < 0.0) deltaTime = 0.0;

    constexpr double fixedStep = vncfg::FIXED_DT;
    frameTimeAccumulator += deltaTime;
    int steps = 0;
    while (frameTimeAccumulator >= fixedStep && steps < vncfg::MAX_FIXED_STEPS) {
        app->fixed_update(fixedStep);
        frameTimeAccumulator -= fixedStep;
        ++steps;
    }
    if (frameTimeAccumulator > fixedStep) frameTimeAccumulator = fixedStep;

    app->update(deltaTime);
    app->draw();
    InputState::endFrame();

    if (app->quitRequested()) return SDL_APP_SUCCESS;
    return SDL_APP_CONTINUE;
}

void SDLCALL SDL_AppQuit(void* appstate, SDL_AppResult result) {
    (void)result;
    delete static_cast<Application*>(appstate);
    ApplicationContext::getInstance().set<Application*>("app", nullptr);
    TTF_Quit();
}
