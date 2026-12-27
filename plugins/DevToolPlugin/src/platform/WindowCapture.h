#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct SDL_Window;

namespace devtool::platform {

// 抓取窗口客户区画面并输出 RGBA32 字节流（每像素 4 字节 R,G,B,A，按行紧凑排列）。
// 成功返回 true 且 outW/outH > 0；不支持的平台或失败返回 false 并填充 errMsg。
bool captureWindowRgba(SDL_Window* window, int& outW, int& outH,
                       std::vector<uint8_t>& outRgba, std::string& errMsg);

} // namespace devtool::platform
