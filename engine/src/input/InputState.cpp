#include "InputState.h"

#include <array>

namespace {
    using KeyArray = std::array<bool, SDL_SCANCODE_COUNT>;

    KeyArray& downArray() { static KeyArray arr{}; return arr; }
    KeyArray& pressedArray() { static KeyArray arr{}; return arr; }
    KeyArray& releasedArray() { static KeyArray arr{}; return arr; }

    bool validScancode(SDL_Scancode scancode) {
        return scancode >= 0 && scancode < SDL_SCANCODE_COUNT;
    }
}

void InputState::handleEvent(const SDL_Event& event) {
    if (event.type == SDL_EVENT_KEY_DOWN) {
        const SDL_Scancode sc = event.key.scancode;
        if (!validScancode(sc)) return;
        auto& down = downArray();
        // 双重过滤 repeat：忽略显式 repeat 标志，且已经处于按住状态时不重复触发刚按下。
        if (!event.key.repeat && !down[sc]) {
            pressedArray()[sc] = true;
        }
        down[sc] = true;
    } else if (event.type == SDL_EVENT_KEY_UP) {
        const SDL_Scancode sc = event.key.scancode;
        if (!validScancode(sc)) return;
        if (downArray()[sc]) {
            releasedArray()[sc] = true;
        }
        downArray()[sc] = false;
    } else if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
        // 窗口失去焦点时松开全部按键，避免切回窗口后方向键“粘住”。
        clear();
    }
}

void InputState::endFrame() {
    pressedArray().fill(false);
    releasedArray().fill(false);
}

void InputState::clear() {
    downArray().fill(false);
    pressedArray().fill(false);
    releasedArray().fill(false);
}

bool InputState::isDown(SDL_Scancode scancode) {
    return validScancode(scancode) && downArray()[scancode];
}

bool InputState::isPressed(SDL_Scancode scancode) {
    return validScancode(scancode) && pressedArray()[scancode];
}

bool InputState::isReleased(SDL_Scancode scancode) {
    return validScancode(scancode) && releasedArray()[scancode];
}
