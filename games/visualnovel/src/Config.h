#pragma once

// OpenVisualNovel 工程自己的窗口与主循环参数（比例对齐原作 conf.lua 的 1920x1080 逻辑分辨率）。
namespace vncfg {
    inline constexpr const char* WINDOW_TITLE = "OpenVisualNovel";
    inline constexpr const char* WINDOW_ICON = "assets/images/icon/icon.jpg";
    inline constexpr int WINDOW_WIDTH = 1200;   // 16:9 与 1920x1080 等比
    inline constexpr int WINDOW_HEIGHT = 675;
    inline constexpr int VSYNC = 0;

    inline constexpr double FIXED_DT = 1.0 / 60.0;
    inline constexpr double MAX_FRAME_DT = 0.25;
    inline constexpr int MAX_FIXED_STEPS = 8;
}
