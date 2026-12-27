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
class DemogameApplication:public Application{
private:
    // 成员按声明逆序析构：sceneManager 最先析构且不触碰 Scene；
    // ownedScenes 次之析构（触发剩余活跃 Scene 的 end），最后 ownedSystems 析构，System 本体始终存活。
    std::vector<std::unique_ptr<ecs::System>> ownedSystems;
    std::vector<std::unique_ptr<ecs::Scene>> ownedScenes;
    ecs::SceneManager sceneManager;
public:
    ~DemogameApplication()override = default;
    void init()override;
    void fixed_update(double deltaTime)override {
        sceneManager.fixed_update(deltaTime);
    };
    void update(double deltaTime)override;
    void draw()override {
        sceneManager.draw();
    };
};


#endif //GAMEENGINE_DEMOGAMEAPPLICATION_H
