//
// Created by XL0002 on 2026/12/25.
//

#pragma once

#include "JoystickEventListener.h"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_joystick.h>

#include <map>
#include <set>
#include <string>
#include <unordered_map>

#if defined(_WIN32) && defined(MyJoystickBridgePlugin_EXPORTS)
#define JOYSTICKBRIDGE_API __declspec(dllexport)
#elif defined(_WIN32)
#define JOYSTICKBRIDGE_API __declspec(dllimport)
#else
#define JOYSTICKBRIDGE_API
#endif

/**
 * 手柄桥接插件：
 * 1. 从主循环接收 SDL_Event（不要另开 SDL_PollEvent 抢主循环事件）；
 * 2. 转成 JoystickEvent 交给 MyJoystickCore 分发中心；
 * 3. 核心库回调里更新按键/轴状态缓存，并通过引擎 EventBus 发布 "input.joystick"（载荷为 JoystickEvent）。
 */
class JOYSTICKBRIDGE_API MyJoystickBridge {
public:
    // EventBus 主题名；订阅载荷用 std::any_cast<JoystickEvent>（或 const JoystickEvent&）读取。
    static constexpr const char* EVENT_NAME = "input.joystick";

    MyJoystickBridge() = default;
    ~MyJoystickBridge();

    MyJoystickBridge(const MyJoystickBridge&) = delete;
    MyJoystickBridge& operator=(const MyJoystickBridge&) = delete;

    // 初始化 MyJoystickCore 监听中心和 SDL Joystick 子系统；重复调用安全。
    bool init();
    // 注销监听器、关闭已打开手柄并退出核心库；重复调用安全。
    void shutdown();

    // 每帧在主循环 SDL_PollEvent 里调用，只消费手柄相关事件，不影响键盘/窗口事件。
    void handleSDLEvent(const SDL_Event& event);

    // 直接注入一个手柄事件（也用于无手柄时的自测）。
    bool submitEvent(const JoystickEvent& event);

    // 轮询式状态查询（在 EventBus 回调之外也能随时读到最新状态）。
    bool isButtonDown(int deviceId, int button) const;
    int getAxisValue(int deviceId, int axis) const;
    // 当前任意一个已打开手柄的 deviceId；没有手柄时返回 -1。
    int getFirstDeviceId() const;

private:
    static void onCoreEvent(const JoystickEvent* event, void* userData);
    void updateState(const JoystickEvent& event);

    JoystickEventListener core;
    std::uint64_t listenerId = 0;
    bool initialized = false;
    bool ownsJoystickSubsystem = false;

    // 当前已打开的 SDL_Joystick，key 为 SDL_JoystickID。
    std::unordered_map<SDL_JoystickID, SDL_Joystick*> joysticks;
    // (deviceId, controlIndex) -> 最新值 / 是否按下。
    std::map<std::pair<int, int>, int> axisValues;
    std::set<std::pair<int, int>> pressedButtons;
};
