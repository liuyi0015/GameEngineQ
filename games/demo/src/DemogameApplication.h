//
// Created by XL0002 on 2026/7/17.
//

#ifndef GAMEENGINE_DEMOGAMEAPPLICATION_H
#define GAMEENGINE_DEMOGAMEAPPLICATION_H
#include <memory>
#include <vector>

#include "core/Application.h"
#include "ecs/Scene.h"
#include "ecs/SceneManager.h"
#include "MyJoystickBridge.h"
class DemogameApplication:public Application{
private:
    MyJoystickBridge joystickBridge;
    // 成员按声明逆序析构：sceneManager 最先析构且不触碰 Scene；
    // ownedScenes 次之析构（触发剩余活跃 Scene 的 end），ownedSystems 随后析构，joystickBridge 最后关闭。
    std::vector<std::unique_ptr<ecs::System>> ownedSystems;
    std::vector<std::unique_ptr<ecs::Scene>> ownedScenes;
    ecs::SceneManager sceneManager;
public:
    ~DemogameApplication()override = default;
    void init()override;
    void handleSDLEvent(const SDL_Event& event) { joystickBridge.handleSDLEvent(event); }
    void fixed_update(double deltaTime)override {
        sceneManager.fixed_update(deltaTime);
    };
    void update(double deltaTime)override;
    void draw()override {
        sceneManager.draw();
    };
};


#endif //GAMEENGINE_DEMOGAMEAPPLICATION_H
