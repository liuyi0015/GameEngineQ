#include "platform/WindowCapture.h"

namespace devtool::platform {

bool captureWindowRgba(SDL_Window* /*window*/, int& outW, int& outH,
                       std::vector<uint8_t>& outRgba, std::string& errMsg) {
    outW = 0;
    outH = 0;
    outRgba.clear();
    errMsg = "当前平台尚未实现插件窗口截图（已记录文本坐标与附近实体）";
    return false;
}

} // namespace devtool::platform
