//
// Created by XL0002 on 2026/12/25.
//

#include "MyJoystickBridge.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_joystick.h>

#include "core/EventBus.h"

MyJoystickBridge::~MyJoystickBridge() {
    shutdown();
}

bool MyJoystickBridge::init() {
    if (initialized) {
        return true;
    }

    // 记录调用前 Joystick 子系统是否已由外部开启，避免退出时误关别人的子系统。
    ownsJoystickSubsystem = (SDL_WasInit(SDL_INIT_JOYSTICK) == 0);
    if (ownsJoystickSubsystem && !SDL_InitSubSystem(SDL_INIT_JOYSTICK)) {
        SDL_Log("MyJoystickBridge: SDL_InitSubSystem(SDL_INIT_JOYSTICK) 失败: %s", SDL_GetError());
        return false;
    }

    if (!core.CoreInitialize()) {
        SDL_Log("MyJoystickBridge: CoreInitialize 失败");
        if (ownsJoystickSubsystem) {
            SDL_QuitSubSystem(SDL_INIT_JOYSTICK);
            ownsJoystickSubsystem = false;
        }
        return false;
    }

    listenerId = core.AddEventListener(&MyJoystickBridge::onCoreEvent, this);
    initialized = true;

    // 已连接的手柄会在后续以 SDL_EVENT_JOYSTICK_ADDED 进入主循环事件队列，由 handleSDLEvent 统一打开。
    SDL_Log("MyJoystickBridge: 初始化成功");
    return true;
}

void MyJoystickBridge::shutdown() {
    if (!initialized) {
        return;
    }

    core.RemoveEventListener(listenerId);
    listenerId = 0;
    core.CoreShutdown();

    for (auto& [id, joystick] : joysticks) {
        if (joystick) {
            SDL_CloseJoystick(joystick);
        }
    }
    joysticks.clear();
    axisValues.clear();
    pressedButtons.clear();

    if (ownsJoystickSubsystem) {
        SDL_QuitSubSystem(SDL_INIT_JOYSTICK);
        ownsJoystickSubsystem = false;
    }
    initialized = false;
}

void MyJoystickBridge::handleSDLEvent(const SDL_Event& event) {
    if (!initialized) {
        return;
    }

    JoystickEvent ev{};
    switch (event.type) {
        case SDL_EVENT_JOYSTICK_ADDED: {
            const SDL_JoystickID id = event.jdevice.which;
            if (joysticks.find(id) == joysticks.end()) {
                SDL_Joystick* joystick = SDL_OpenJoystick(id);
                if (!joystick) {
                    SDL_Log("MyJoystickBridge: 打开手柄失败 id=%u: %s", static_cast<unsigned>(id), SDL_GetError());
                    return;
                }
                joysticks.emplace(id, joystick);
            }
            ev.type = JOYSTICK_EVENT_CONNECTED;
            ev.deviceId = static_cast<int>(id);
            break;
        }
        case SDL_EVENT_JOYSTICK_REMOVED: {
            const SDL_JoystickID id = event.jdevice.which;
            auto it = joysticks.find(id);
            if (it != joysticks.end()) {
                SDL_CloseJoystick(it->second);
                joysticks.erase(it);
            }
            ev.type = JOYSTICK_EVENT_DISCONNECTED;
            ev.deviceId = static_cast<int>(id);
            break;
        }
        case SDL_EVENT_JOYSTICK_AXIS_MOTION:
            ev.type = JOYSTICK_EVENT_AXIS_MOTION;
            ev.deviceId = static_cast<int>(event.jaxis.which);
            ev.controlIndex = event.jaxis.axis;
            ev.value = event.jaxis.value;
            break;
        case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
            ev.type = JOYSTICK_EVENT_BUTTON_DOWN;
            ev.deviceId = static_cast<int>(event.jbutton.which);
            ev.controlIndex = event.jbutton.button;
            break;
        case SDL_EVENT_JOYSTICK_BUTTON_UP:
            ev.type = JOYSTICK_EVENT_BUTTON_UP;
            ev.deviceId = static_cast<int>(event.jbutton.which);
            ev.controlIndex = event.jbutton.button;
            break;
        case SDL_EVENT_JOYSTICK_HAT_MOTION:
            ev.type = JOYSTICK_EVENT_HAT_MOTION;
            ev.deviceId = static_cast<int>(event.jhat.which);
            ev.controlIndex = event.jhat.hat;
            ev.value = event.jhat.value;
            break;
        case SDL_EVENT_JOYSTICK_BALL_MOTION:
            ev.type = JOYSTICK_EVENT_BALL_MOTION;
            ev.deviceId = static_cast<int>(event.jball.which);
            ev.controlIndex = event.jball.ball;
            ev.value = event.jball.xrel;
            ev.value2 = event.jball.yrel;
            break;
        case SDL_EVENT_JOYSTICK_BATTERY_UPDATED:
            ev.type = JOYSTICK_EVENT_BATTERY_UPDATED;
            ev.deviceId = static_cast<int>(event.jbattery.which);
            ev.value = event.jbattery.percent;
            ev.value2 = static_cast<int>(event.jbattery.state);
            break;
        default:
            return;
    }

    submitEvent(ev);
}

bool MyJoystickBridge::submitEvent(const JoystickEvent& event) {
    if (!initialized) {
        return false;
    }
    return core.SubmitJoystickEvent(&event);
}

bool MyJoystickBridge::isButtonDown(int deviceId, int button) const {
    return pressedButtons.contains({deviceId, button});
}

int MyJoystickBridge::getAxisValue(int deviceId, int axis) const {
    auto it = axisValues.find({deviceId, axis});
    return it != axisValues.end() ? it->second : 0;
}

int MyJoystickBridge::getFirstDeviceId() const {
    return joysticks.empty() ? -1 : static_cast<int>(joysticks.begin()->first);
}

void MyJoystickBridge::updateState(const JoystickEvent& event) {
    const auto key = std::make_pair(event.deviceId, event.controlIndex);
    switch (event.type) {
        case JOYSTICK_EVENT_AXIS_MOTION:
        case JOYSTICK_EVENT_HAT_MOTION:
            axisValues[key] = event.value;
            break;
        case JOYSTICK_EVENT_BUTTON_DOWN:
            pressedButtons.insert(key);
            break;
        case JOYSTICK_EVENT_BUTTON_UP:
            pressedButtons.erase(key);
            break;
        case JOYSTICK_EVENT_DISCONNECTED: {
            // 设备拔出时清掉它的残留按键/轴状态。
            for (auto it = axisValues.begin(); it != axisValues.end();) {
                if (it->first.first == event.deviceId) it = axisValues.erase(it);
                else ++it;
            }
            for (auto it = pressedButtons.begin(); it != pressedButtons.end();) {
                if (it->first == event.deviceId) it = pressedButtons.erase(it);
                else ++it;
            }
            break;
        }
        default:
            break;
    }
}

void MyJoystickBridge::onCoreEvent(const JoystickEvent* event, void* userData) {
    if (!event || !userData) {
        return;
    }
    auto* self = static_cast<MyJoystickBridge*>(userData);
    self->updateState(*event);
    EventBus::getInstance().publish(EVENT_NAME, *event);
}
