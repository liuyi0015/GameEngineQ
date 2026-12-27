#include "platform/WindowCapture.h"

#include <windows.h>

#include <SDL3/SDL_video.h>

namespace devtool::platform {

// 通过桌面 DC 对客户区所在屏幕矩形做 BitBlt（走 DWM 合成后的像素，对 SDL3 GPU/Vulkan 交换链比 PrintWindow 可靠；
// 使用场景为玩家正在前台游玩按 F8，窗口未被遮挡）。
bool captureWindowRgba(SDL_Window* window, int& outW, int& outH,
                       std::vector<uint8_t>& outRgba, std::string& errMsg) {
    outW = 0;
    outH = 0;
    outRgba.clear();
    if (window == nullptr) {
        errMsg = "SDL_Window 为空";
        return false;
    }
    SDL_PropertiesID props = SDL_GetWindowProperties(window);
    HWND hwnd = static_cast<HWND>(SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    if (hwnd == nullptr || !IsWindow(hwnd)) {
        errMsg = "无法从 SDL_Window 获取有效 Win32 HWND";
        return false;
    }

    RECT client{0, 0, 0, 0};
    if (!GetClientRect(hwnd, &client)) {
        errMsg = "GetClientRect 失败";
        return false;
    }
    const int w = client.right - client.left;
    const int h = client.bottom - client.top;
    if (w <= 0 || h <= 0) {
        errMsg = "窗口客户区尺寸为 0（可能最小化了）";
        return false;
    }
    POINT origin{0, 0};
    if (!ClientToScreen(hwnd, &origin)) {
        errMsg = "ClientToScreen 失败";
        return false;
    }

    HDC screenDC = GetDC(nullptr);
    if (screenDC == nullptr) {
        errMsg = "GetDC(nullptr) 失败";
        return false;
    }
    HDC memDC = CreateCompatibleDC(screenDC);
    HBITMAP bitmap = memDC != nullptr ? CreateCompatibleBitmap(screenDC, w, h) : nullptr;
    HGDIOBJ oldObj = (memDC != nullptr && bitmap != nullptr) ? SelectObject(memDC, bitmap) : nullptr;

    bool ok = false;
    if (oldObj != nullptr) {
        ok = BitBlt(memDC, 0, 0, w, h, screenDC, origin.x, origin.y, SRCCOPY | CAPTUREBLT) != 0;
    }

    std::vector<uint8_t> bgra;
    if (ok) {
        bgra.resize(static_cast<size_t>(w) * static_cast<size_t>(h) * 4u);
        BITMAPINFOHEADER bih{};
        bih.biSize = sizeof(BITMAPINFOHEADER);
        bih.biWidth = w;
        bih.biHeight = -h; // 负高度表示自顶向下行序
        bih.biPlanes = 1;
        bih.biBitCount = 32;
        bih.biCompression = BI_RGB;
        ok = GetDIBits(memDC, bitmap, 0, static_cast<UINT>(h), bgra.data(),
                       reinterpret_cast<BITMAPINFO*>(&bih), DIB_RGB_COLORS) != 0;
    }

    // GDI 资源无条件全部释放
    if (oldObj != nullptr && memDC != nullptr) SelectObject(memDC, oldObj);
    if (bitmap != nullptr) DeleteObject(bitmap);
    if (memDC != nullptr) DeleteDC(memDC);
    ReleaseDC(nullptr, screenDC);

    if (!ok) {
        errMsg = "BitBlt / GetDIBits 截取客户区失败";
        bgra.clear();
        return false;
    }

    // BGRA -> RGBA 显式重排，避免 SDL 像素格式掩码歧义
    outRgba.resize(bgra.size());
    for (size_t i = 0; i < bgra.size(); i += 4) {
        outRgba[i + 0] = bgra[i + 2];
        outRgba[i + 1] = bgra[i + 1];
        outRgba[i + 2] = bgra[i + 0];
        outRgba[i + 3] = 255;
    }
    outW = w;
    outH = h;
    return true;
}

} // namespace devtool::platform
