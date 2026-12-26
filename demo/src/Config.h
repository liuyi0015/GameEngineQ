//
// Created by abc17 on 2026/3/3.
//
#pragma once

#include <string>
struct Config {
    // window
    std::string WINDOW_TITLE="MyGame";
    std::string WINDOW_ICON="assets/texture/1.ico";
    int WINDOW_WIDTH=1200;
    int WINDOW_HEIGHT=900;
    bool FULL_SCREEN=false;
    bool RESIZEABLE= true;
    //更新率
    double UPDATE_INTERVAL=0.016;
    // renderer
    int VSYNC=0;
    //windows平台配置
    bool SHOW_CONSOLE;
};
