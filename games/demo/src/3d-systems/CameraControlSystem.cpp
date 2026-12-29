//
// Created by XL0002 on 2026/10/13.
//

#include "CameraControlSystem.h"

#include <cmath>

#include <glm/common.hpp>
#include <glm/trigonometric.hpp>

#include "SDL3/SDL_events.h"
#include "MyJoystickBridge.h"
#include "core/EventBus.h"
#include "ecs/Util.h"
#include "transform/transform3d/Transform3D.h"
#include "transform/transform3d/Transform3DUtil.h"
#include "ecs/util/TransformSceneUtil.h"
#include "ecs/comps/RenderComponents.h"

namespace {
    float normalizeJoystickAxis(int value) {
        constexpr int deadZone = 8000;
        if (std::abs(value) <= deadZone) return 0.0f;
        const float range = value > 0 ? 32767.0f - deadZone : 32768.0f - deadZone;
        return (value > 0 ? value - deadZone : value + deadZone) / range;
    }
}

CameraControlSystem::CameraControlSystem(MyJoystickBridge* bridge)
    : joystickBridge(bridge) {}

void CameraControlSystem::start() {
    rightMouseDown = false;
    // 跨场景共享时自动绑定当前场景第一台 3D 相机，避免沿用旧场景已失效的相机实体 id
    if (scene != nullptr) {
        const auto cameras = ecs::searchEntity<Camera3DComp>(scene);
        if (!cameras.empty()) camera = cameras.front();
    }
    motionSubscribeId=EventBus::getInstance().subscribe("input.mousemotion", [this](std::any param) {
        SDL_MouseMotionEvent event = std::any_cast<const SDL_MouseMotionEvent&>(param);
        rotateCamera(event);
    });
    buttonSubscribeId=EventBus::getInstance().subscribe("input.mousebutton", [this](std::any param) {
        const auto& event = std::any_cast<const SDL_MouseButtonEvent&>(param);
        if (event.button == SDL_BUTTON_RIGHT) {
            rightMouseDown = (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN);
        }
    });
    wheelSubscribeId=EventBus::getInstance().subscribe("input.mousewheel", [this](std::any param) {
        if (scene == nullptr || !ecs::isEntityAlive(scene, camera)) return;
        const auto& event = std::any_cast<const SDL_MouseWheelEvent&>(param);
        auto* transformComp = ecs::getComponentPtr<Transform3DComp>(scene, camera);
        if (transformComp == nullptr) return;
        const glm::vec3 rotation = glm::radians(transformComp->transform.rotation);
        const glm::vec3 forward = Transform3DUtil::matRotate(rotation) * glm::vec4(0.0f, 0.0f, -1.0f, 0.0f);
        // 滚轮向前为正：沿视线方向推近/拉远相机
        transformComp->transform.position += forward * (event.y * 1.5f);
    });
}

void CameraControlSystem::end() {
    EventBus::getInstance().unsubscribe(motionSubscribeId);
    EventBus::getInstance().unsubscribe(buttonSubscribeId);
    EventBus::getInstance().unsubscribe(wheelSubscribeId);
    rightMouseDown = false;
}

void CameraControlSystem::rotateCamera(const SDL_MouseMotionEvent& event) {
    if (!rightMouseDown || scene == nullptr || !ecs::isEntityAlive(scene, camera)) {
        return; // 仅按住鼠标右键拖动时旋转，避免鼠标滑过窗口视角乱飞
    }
    auto* transformComp = ecs::getComponentPtr<Transform3DComp>(scene, camera);
    if (transformComp == nullptr) return;
    float sensitivity = 0.2f;
    float dx = event.xrel * sensitivity;
    float dy = event.yrel * sensitivity;

    transformComp->transform.rotation.x -= dy;
    transformComp->transform.rotation.y -= dx;
    // 俯仰角限制在 [-80, 80] 度内，避免翻过头顶万向节翻转
    transformComp->transform.rotation.x = glm::clamp(transformComp->transform.rotation.x, -80.0f, 80.0f);
}

void CameraControlSystem::fixed_update(double deltaTime) {
    if (scene == nullptr || !ecs::isEntityAlive(scene, camera)) return;
    auto* transformComp = ecs::getComponentPtr<Transform3DComp>(scene, camera);
    if (transformComp == nullptr) return;
    float speed = 15.0f;
    glm::vec3 rotation = glm::radians(transformComp->transform.rotation);
    glm::vec3 forward = Transform3DUtil::matRotate(rotation)*glm::vec4(0.0f, 0.0f, -1.0f, 0.0f);
    glm::vec3 right = Transform3DUtil::matRotate(rotation)*glm::vec4(1.0f, 0.0f, 0.0f, 0.0f);
    const auto* keys = SDL_GetKeyboardState(nullptr);
    float forwardInput = static_cast<float>(keys[SDL_SCANCODE_W] - keys[SDL_SCANCODE_S]);
    float rightInput = static_cast<float>(keys[SDL_SCANCODE_D] - keys[SDL_SCANCODE_A]);
    if (joystickBridge != nullptr) {
        const int deviceId = joystickBridge->getFirstDeviceId();
        if (deviceId >= 0) {
            const float leftX = normalizeJoystickAxis(joystickBridge->getAxisValue(deviceId, 0));
            const float leftY = normalizeJoystickAxis(joystickBridge->getAxisValue(deviceId, 1));
            const float rightX = normalizeJoystickAxis(joystickBridge->getAxisValue(deviceId, 2));
            const float rightY = normalizeJoystickAxis(joystickBridge->getAxisValue(deviceId, 3));
            rightInput += leftX;
            forwardInput -= leftY;

            constexpr float lookSpeed = 100.0f;
            const float dt = static_cast<float>(deltaTime);
            transformComp->transform.rotation.y -= rightX * lookSpeed * dt;
            transformComp->transform.rotation.x -= rightY * lookSpeed * dt;
            transformComp->transform.rotation.x = glm::clamp(transformComp->transform.rotation.x, -80.0f, 80.0f);
        }
    }
    const float dt = static_cast<float>(deltaTime);
    transformComp->transform.position += (forward * forwardInput + right * rightInput) * speed * dt;
}
