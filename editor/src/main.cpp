#include <exception>
#include <iostream>
#include <string>

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include "EditorApplication.h"

#ifdef _WIN32
#include <windows.h>
#endif

int main(int argc, char* argv[]) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    const std::string initialScene = argc > 1 ? argv[1] : "assets/scenes/sample.scene.json";

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        std::cerr << "SDL 初始化失败: " << SDL_GetError() << std::endl;
        return 1;
    }
    SDL_Window* window = SDL_CreateWindow(
        "GameEngineQ - 场景变换编辑器 (GPU)",
        1440, 900,
        SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (window == nullptr) {
        std::cerr << "创建编辑器窗口失败: " << SDL_GetError() << std::endl;
        SDL_Quit();
        return 1;
    }

    EditorApplication application;
    int exitCode = 0;
    try {
        application.initialize(window, initialScene);
        bool running = true;
        while (running) {
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                if (event.type == SDL_EVENT_QUIT ||
                    (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && event.window.windowID == SDL_GetWindowID(window))) {
                    running = false;
                }
                application.handleEvent(event);
            }
            if (!running) break;
            application.frame();
        }
    } catch (const std::exception& error) {
        std::cerr << "编辑器运行失败: " << error.what() << std::endl;
        exitCode = 1;
    }

    application.shutdown();
    SDL_DestroyWindow(window);
    SDL_Quit();
    return exitCode;
}
