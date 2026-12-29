#define SDL_MAIN_USE_CALLBACKS 1

#include <iostream>
#include <memory>

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3_ttf/SDL_ttf.h>

#include "CityApplication.h"
#include "Config.h"
#include "core/Application.h"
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
    constexpr double FIXED_DT = citycfg::FIXED_DT;
}

SDL_AppResult SDLCALL SDL_AppInit(void** appstate, int argc, char* argv[]) {
    *appstate = nullptr;
    (void)argc;
    (void)argv;
#if _WIN32
    SetConsoleOutputCP(65001);
#endif

    ApplicationContext::getInstance().set<int>("vsync", citycfg::VSYNC);
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        std::cerr << "SDL_Init 失败: " << SDL_GetError() << std::endl;
        return SDL_APP_FAILURE;
    }
    if (!TTF_Init()) {
        std::cerr << "TTF_Init 失败: " << SDL_GetError() << std::endl;
        return SDL_APP_FAILURE;
    }

    SDL_Window* window = SDL_CreateWindow(citycfg::WINDOW_TITLE, citycfg::WINDOW_WIDTH, citycfg::WINDOW_HEIGHT, SDL_WINDOW_RESIZABLE);
    if (!window) {
        std::cerr << "创建窗口失败: " << SDL_GetError() << std::endl;
        TTF_Quit();
        SDL_Quit();
        return SDL_APP_FAILURE;
    }
    ApplicationContext::getInstance().set<SDL_Window*>("window", window);

    auto app = std::make_unique<CityApplication>();
    ApplicationContext::getInstance().set<Application*>("app", app.get());
    try {
        app->init();
    } catch (const std::exception& e) {
        ApplicationContext::getInstance().set<Application*>("app", nullptr);
        std::cerr << "CityApplication init 失败: " << e.what() << std::endl;
        delete app.release();
        TTF_Quit();
        SDL_Quit();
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
    auto* app = static_cast<CityApplication*>(appstate);
    if (app) app->handleEvent(*event);
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDLCALL SDL_AppIterate(void* appstate) {
    auto* app = static_cast<CityApplication*>(appstate);
    if (!app) return SDL_APP_SUCCESS;

    EventBus::getInstance().consumeEvents();
    const Uint64 now = SDL_GetTicks();
    double deltaTime = static_cast<double>(now - lastTick) / 1000.0;
    lastTick = now;
    if (deltaTime > citycfg::MAX_FRAME_DT) deltaTime = citycfg::MAX_FRAME_DT;
    if (deltaTime < 0.0) deltaTime = 0.0;

    if (InputState::isPressed(SDL_SCANCODE_F11)) app->toggleDebugPause();
    if (InputState::isPressed(SDL_SCANCODE_F12)) app->requestDebugStep();

    if (!app->isDebugPaused()) {
        frameTimeAccumulator += deltaTime;
        int steps = 0;
        while (frameTimeAccumulator >= FIXED_DT && steps < citycfg::MAX_FIXED_STEPS) {
            app->fixed_update(FIXED_DT);
            frameTimeAccumulator -= FIXED_DT;
            ++steps;
        }
        if (steps >= citycfg::MAX_FIXED_STEPS) frameTimeAccumulator = 0.0; // 防螺旋死亡
        app->update(deltaTime);
    } else {
        // 暂停期间丢弃墙钟累积，恢复时不会补跑一大段物理；单步只跑一个固定物理步和一个逻辑帧。
        frameTimeAccumulator = 0.0;
        app->updatePausedDiagnostics();
        if (app->consumeDebugStep()) {
            app->fixed_update(FIXED_DT);
            app->update(FIXED_DT);
        }
    }
    app->draw();
    InputState::endFrame();

    if (app->quitRequested()) return SDL_APP_SUCCESS;
    return SDL_APP_CONTINUE;
}

void SDLCALL SDL_AppQuit(void* appstate, SDL_AppResult result) {
    (void)result;
    delete static_cast<CityApplication*>(appstate);
    ApplicationContext::getInstance().set<Application*>("app", nullptr);
    TTF_Quit();
    SDL_Quit();
}
