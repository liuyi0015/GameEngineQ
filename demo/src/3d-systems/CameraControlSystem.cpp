//
// Created by XL0002 on 2026/10/13.
//

#include "CameraControlSystem.h"

#include "SDL3/SDL_events.h"
#include "core/EventBus.h"
#include "ecs/Util.h"
#include "transform/transform3d/Transform3D.h"
#include "ecs/util/TransformSceneUtil.h"
#include "glm/detail/func_trigonometric.inl"

void CameraControlSystem::start() {
    motionSubscribeId=EventBus::getInstance().subscribe("input.mousemotion", [this](std::any param) {
        SDL_MouseMotionEvent event = std::any_cast<const SDL_MouseMotionEvent&>(param);
        rotateCamera(event);
    });
    keyboardSubscribeId=EventBus::getInstance().subscribe("input.keyboard", [this](std::any param) {

    });
}

void CameraControlSystem::end() {
    EventBus::getInstance().unsubscribe(motionSubscribeId);
    EventBus::getInstance().unsubscribe(keyboardSubscribeId);
}

//只有上下左右，没有面顺面反
void CameraControlSystem::rotateCamera(const SDL_MouseMotionEvent& event) {
    //根据鼠标移动更新摄像机的朝向
    //这里可以使用摄像机的旋转矩阵或者四元数来更新朝向
    //假设我们有一个摄像机对象camera，它有一个方法rotate(dx, dy)来旋转摄像机
    float sensitivity = 0.1f; // 鼠标灵敏度
    float dx = event.xrel * sensitivity;
    float dy = event.yrel * sensitivity;

    // 更新摄像机的朝向
    ecs::getComponentPtr<Transform3DComp>(scene, camera)->transform.rotation.x += dy;
    ecs::getComponentPtr<Transform3DComp>(scene, camera)->transform.rotation.y += dx;
}
void CameraControlSystem::fixed_update(double deltaTime) {
    float speed = 100.0f;
    glm::vec3 rotation = ecs::getComponentPtr<Transform3DComp>(scene, camera)->transform.rotation;
    glm::vec3 forward = Transform3DUtil::matRotate(glm::radians(rotation))*glm::vec4(0.0f, 0.0f, -1.0f, 0.0f);
    glm::vec3 right = Transform3DUtil::matRotate(glm::radians(rotation))*glm::vec4(1.0f, 0.0f, 0.0f, 0.0f);
    // std::cout << ecs::getComponentPtr<Transform3DComp>(scene, camera)->transform.position.x
    // << " " << ecs::getComponentPtr<Transform3DComp>(scene, camera)->transform.position.y
    // << " " << ecs::getComponentPtr<Transform3DComp>(scene, camera)->transform.position.z << std::endl;
    if (SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_W]) {
        ecs::getComponentPtr<Transform3DComp>(scene, camera)->transform.position += forward * speed * static_cast<float>(deltaTime);
    }
    if (SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_S]) {
        ecs::getComponentPtr<Transform3DComp>(scene, camera)->transform.position -= forward * speed * static_cast<float>(deltaTime);
    }
    if (SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_D]) {
        ecs::getComponentPtr<Transform3DComp>(scene, camera)->transform.position += right * speed * static_cast<float>(deltaTime);
    }
    if (SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_A]) {
        ecs::getComponentPtr<Transform3DComp>(scene, camera)->transform.position -= right * speed * static_cast<float>(deltaTime);
    }
}