//
// Created by XL0002 on 2026/12/25.
//

#pragma once

#ifdef JOYSTICKCORE_EXPORTS
#define JOYSTICKCORE_API __declspec(dllexport)
#else
#define JOYSTICKCORE_API __declspec(dllimport)
#endif

#include <cstdint>
#include <map>

extern "C" {


typedef enum EJoystickEventType
{
    JOYSTICK_EVENT_CONNECTED,
    JOYSTICK_EVENT_DISCONNECTED,
    JOYSTICK_EVENT_AXIS_MOTION,
    JOYSTICK_EVENT_BUTTON_DOWN,
    JOYSTICK_EVENT_BUTTON_UP,
    JOYSTICK_EVENT_HAT_MOTION,
    JOYSTICK_EVENT_BALL_MOTION,
    JOYSTICK_EVENT_BATTERY_UPDATED
} EJoystickEventType;

// For axis/button/hat/ball events, controlIndex identifies the control.
// value is the axis/hat value, battery percentage, or ball x delta;
// value2 is the ball y delta or battery state. Unused fields are zero.
typedef struct
{
    EJoystickEventType type;
    int deviceId;
    int controlIndex;
    int value;
    int value2;
} JoystickEvent;

// event is valid only for the duration of the callback; userData is caller-owned.
typedef void (*JoystickEventCallback)(const JoystickEvent* event, void* userData);

class JoystickEventListener {
private:
    std::map<std::uint64_t, JoystickEventCallback> listeners;
    std::map<std::uint64_t, void*> userDatas;
public:
    /**
     *
     * @return 是否成功
     */
    JOYSTICKCORE_API bool CoreInitialize();

    /**
     *
     */
    JOYSTICKCORE_API void CoreShutdown();

    JOYSTICKCORE_API std::uint64_t AddEventListener(
        JoystickEventCallback callback,
        void* userData);

    JOYSTICKCORE_API bool RemoveEventListener(std::uint64_t listenerId);

    JOYSTICKCORE_API bool SubmitJoystickEvent(const JoystickEvent* event);

};

}

