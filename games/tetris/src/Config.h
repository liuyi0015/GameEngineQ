#pragma once

#include <string>

// 俄罗斯方块自身的窗口与循环配置（不依赖 demo 目录下的 Config.h）。
struct TetrisConfig {
    std::string WINDOW_TITLE = "TetrisGame";
    int WINDOW_WIDTH = 640;
    int WINDOW_HEIGHT = 576;
    bool RESIZEABLE = true;
    // 固定逻辑步长（秒）：默认 60Hz（原作下落/按键计时在规则层按秒累积，与此解耦）。
    double UPDATE_INTERVAL = 0.016;
    int VSYNC = 1;
    // 主循环防大步长与单帧最大补步数（原来写死在 main.cpp）
    double MAX_FRAME_TIME = 0.25;
    int MAX_FIXED_STEPS = 8;
};
