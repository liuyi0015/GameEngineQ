#include "TestFramework.h"

#include "input/InputState.h"

namespace {
    SDL_Event makeKeyEvent(SDL_EventType type, SDL_Scancode scancode, bool repeat = false) {
        SDL_Event event{};
        event.type = type;
        if (type == SDL_EVENT_KEY_DOWN || type == SDL_EVENT_KEY_UP) {
            event.key.type = type;
            event.key.scancode = scancode;
            event.key.repeat = repeat;
        }
        return event;
    }
}

TEST_CASE("input/InputState tracks down pressed released and ignores OS repeat") {
    InputState::clear();
    const SDL_Event down = makeKeyEvent(SDL_EVENT_KEY_DOWN, SDL_SCANCODE_LEFT);
    InputState::handleEvent(down);
    CHECK_TRUE(InputState::isDown(SDL_SCANCODE_LEFT));
    CHECK_TRUE(InputState::isPressed(SDL_SCANCODE_LEFT));
    CHECK_FALSE(InputState::isReleased(SDL_SCANCODE_LEFT));
    CHECK_FALSE(InputState::isDown(SDL_SCANCODE_RIGHT));

    InputState::endFrame(); // 下一帧：按住状态保留，瞬时 pressed 清除
    CHECK_TRUE(InputState::isDown(SDL_SCANCODE_LEFT));
    CHECK_FALSE(InputState::isPressed(SDL_SCANCODE_LEFT));

    // 系统键盘 repeat 事件不应再次产生 isPressed
    InputState::handleEvent(makeKeyEvent(SDL_EVENT_KEY_DOWN, SDL_SCANCODE_LEFT, true));
    CHECK_FALSE(InputState::isPressed(SDL_SCANCODE_LEFT));

    // 松开当帧：isReleased 为真且 isDown 为假；endFrame 后 released 清除
    InputState::handleEvent(makeKeyEvent(SDL_EVENT_KEY_UP, SDL_SCANCODE_LEFT));
    CHECK_FALSE(InputState::isDown(SDL_SCANCODE_LEFT));
    CHECK_TRUE(InputState::isReleased(SDL_SCANCODE_LEFT));
    InputState::endFrame();
    CHECK_FALSE(InputState::isReleased(SDL_SCANCODE_LEFT));

    // 即使重复收到 KEY_DOWN（down 已为 true）也不重复标记 isPressed
    InputState::handleEvent(makeKeyEvent(SDL_EVENT_KEY_DOWN, SDL_SCANCODE_W, false));
    InputState::endFrame();
    InputState::handleEvent(makeKeyEvent(SDL_EVENT_KEY_DOWN, SDL_SCANCODE_W, false));
    CHECK_FALSE(InputState::isPressed(SDL_SCANCODE_W));
    CHECK_TRUE(InputState::isDown(SDL_SCANCODE_W));
}

TEST_CASE("input/InputState clears held keys on focus loss") {
    InputState::clear();
    InputState::handleEvent(makeKeyEvent(SDL_EVENT_KEY_DOWN, SDL_SCANCODE_D));
    CHECK_TRUE(InputState::isDown(SDL_SCANCODE_D));

    SDL_Event focusLost{};
    focusLost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    InputState::handleEvent(focusLost);
    CHECK_FALSE(InputState::isDown(SDL_SCANCODE_D));
    CHECK_FALSE(InputState::isPressed(SDL_SCANCODE_D));
}
