#define SDL_MAIN_USE_CALLBACKS 1

#include <iostream>
#include <memory>

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3_ttf/SDL_ttf.h>

#include "Config.h"
#include "TetrisApplication.h"
#include "core/Application.h"
#include "core/Context.hpp"
#include "core/EventBus.h"
#include "input/InputMapping.h"
#include "input/InputState.h"

#if _WIN32
#include <windows.h>
#endif

static Uint32 lastTick = 0;
static Uint32 lastSecondTick = 0;
static int frameCount = 0;
static double frameTimeAccumulator = 0.0;

// 生命周期顺序：SDL 先泵事件并调 SDL_AppEvent（InputMapping）→ 本函数先消费 EventBus → fixed/update → draw。
SDL_AppResult SDLCALL SDL_AppInit(void** appstate, int argc, char* argv[]) {
    *appstate = nullptr;
    (void)argc;
    (void)argv;
#if _WIN32
    SetConsoleOutputCP(65001);
#endif

    TetrisConfig config;
    ApplicationContext::getInstance().set<TetrisConfig>("tetris.config", config);
    ApplicationContext::getInstance().set<int>("vsync", config.VSYNC);

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        std::cerr << "SDL_Init 失败: " << SDL_GetError() << "，尝试回退 dummy 无头视频驱动..." << std::endl;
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

    SDL_Window* window = SDL_CreateWindow(config.WINDOW_TITLE.c_str(), config.WINDOW_WIDTH,
                                          config.WINDOW_HEIGHT, 0);
    if (!window) {
        // 窗口创建失败（如无显示服务器或 GPU 窗口后端异常）：切到 dummy 驱动再试一次。
        std::cerr << "创建窗口失败: " << SDL_GetError() << "，尝试 dummy 驱动..." << std::endl;
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        if (SDL_InitSubSystem(SDL_INIT_VIDEO)) {
            window = SDL_CreateWindow(config.WINDOW_TITLE.c_str(), config.WINDOW_WIDTH,
                                      config.WINDOW_HEIGHT, 0);
        }
        if (!window) {
            std::cerr << "无头窗口仍创建失败: " << SDL_GetError() << std::endl;
            return SDL_APP_FAILURE;
        }
    }
    SDL_SetWindowResizable(window, config.RESIZEABLE);
    ApplicationContext::getInstance().set("window", window);

    auto app = std::make_unique<TetrisApplication>();
    ApplicationContext::getInstance().set<Application*>("app", app.get());
    try {
        app->init();
    } catch (const std::exception& e) {
        ApplicationContext::getInstance().set<Application*>("app", nullptr);
        std::cerr << "TetrisApplication init 失败: " << e.what() << std::endl;
        return SDL_APP_FAILURE;
    }

    *appstate = app.release(); // 由 SDL_AppQuit 释放
    lastTick = SDL_GetTicks();
    lastSecondTick = lastTick;
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDLCALL SDL_AppEvent(void* appstate, SDL_Event* event) {
    (void)appstate;
    if (!event) {
        return SDL_APP_CONTINUE;
    }
    if (event->type == SDL_EVENT_QUIT) {
        return SDL_APP_SUCCESS;
    }
    InputMapping::handleInput(*event);
    InputState::handleEvent(*event);
    if (auto* baseApp = ApplicationContext::getInstance().get<Application*>("app")) {
        static_cast<TetrisApplication*>(baseApp)->handleEvent(*event);
    }
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDLCALL SDL_AppIterate(void* appstate) {
    (void)appstate;
    auto* app = ApplicationContext::getInstance().get<Application*>("app");
    if (!app) {
        return SDL_APP_SUCCESS;
    }
    EventBus::getInstance().consumeEvents();

    const auto config = ApplicationContext::getInstance().get<TetrisConfig>("tetris.config");
    const Uint32 now = SDL_GetTicks();
    double deltaTime = static_cast<double>(now - lastTick) / 1000.0;
    lastTick = now;

    constexpr double MAX_FRAME_TIME = 0.25;
    if (deltaTime > MAX_FRAME_TIME) deltaTime = MAX_FRAME_TIME;
    if (deltaTime < 0.0) deltaTime = 0.0;

    frameTimeAccumulator += deltaTime;
    if (config.UPDATE_INTERVAL > 0.0) {
        constexpr int MAX_FIXED_STEPS = 8;
        int steps = 0;
        while (frameTimeAccumulator >= config.UPDATE_INTERVAL && steps < MAX_FIXED_STEPS) {
            app->fixed_update(config.UPDATE_INTERVAL);
            frameTimeAccumulator -= config.UPDATE_INTERVAL;
            ++steps;
        }
        if (frameTimeAccumulator > config.UPDATE_INTERVAL) frameTimeAccumulator = config.UPDATE_INTERVAL;
    } else {
        frameTimeAccumulator = 0.0;
    }

    app->update(deltaTime);
    if (static_cast<TetrisApplication*>(app)->quitRequested()) {
        return SDL_APP_SUCCESS; // 主菜单 Esc 退出：交给 SDL_AppQuit 释放资源
    }
    app->draw();

    frameCount++;
    if (now - lastSecondTick >= 1000) {
        std::cout << "FPS: " << frameCount << std::endl;
        frameCount = 0;
        lastSecondTick = now;
    }
    InputState::endFrame(); // 本帧逻辑与绘制均已读完 pressed/released，帧尾清空瞬时状态
    return SDL_APP_CONTINUE;
}

void SDLCALL SDL_AppQuit(void* appstate, SDL_AppResult result) {
    (void)result;
    // SDL_AppQuit 收到的 appstate 就是 SDL_AppInit 写入 *appstate 的指针值（不是 void**）。
    delete static_cast<Application*>(appstate); // 内部先释放 Label 字体与 surface，再调用下面的 TTF_Quit
    ApplicationContext::getInstance().set<Application*>("app", nullptr);
    TTF_Quit();
    // SDL 在本回调返回后会自动调用 SDL_Quit()，这里不重复调用。
}
