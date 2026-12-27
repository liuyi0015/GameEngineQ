#include "UiInput.h"

void UiInput::handleEvent(const SDL_Event& event) {
    switch (event.type) {
        case SDL_EVENT_MOUSE_MOTION:
            mouseX = event.motion.x;
            mouseY = event.motion.y;
            mouseInside = true;
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            mouseX = event.button.x;
            mouseY = event.button.y;
            if (event.button.button == SDL_BUTTON_LEFT) {
                leftDown = true;
                leftPressedThisFrame = true;
            } else if (event.button.button == SDL_BUTTON_RIGHT) {
                rightPressedThisFrame = true;
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            mouseX = event.button.x;
            mouseY = event.button.y;
            if (event.button.button == SDL_BUTTON_LEFT) {
                leftDown = false;
                leftReleasedThisFrame = true;
            } else if (event.button.button == SDL_BUTTON_RIGHT) {
                rightReleasedThisFrame = true;
            }
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            mouseX = event.wheel.mouse_x;
            mouseY = event.wheel.mouse_y;
            wheelDeltaY += event.wheel.y;
            break;
        case SDL_EVENT_WINDOW_MOUSE_ENTER:
            mouseInside = true;
            break;
        case SDL_EVENT_WINDOW_MOUSE_LEAVE:
            mouseInside = false;
            break;
        default:
            break;
    }
}

void UiInput::endFrame() {
    leftPressedThisFrame = false;
    leftReleasedThisFrame = false;
    rightPressedThisFrame = false;
    rightReleasedThisFrame = false;
    wheelDeltaY = 0.0f;
}
