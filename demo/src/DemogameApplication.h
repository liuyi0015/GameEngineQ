//
// Created by XL0002 on 2026/7/17.
//

#ifndef GAMEENGINE_DEMOGAMEAPPLICATION_H
#define GAMEENGINE_DEMOGAMEAPPLICATION_H
#include <memory>
#include <vector>

#include "core/Application.h"
#include "ecs/Scene.h"
class DemogameApplication:public Application{
private:
    // 成员按声明逆序析构：先声明的 ownedSystems 后析构，保证 ownedScenes 析构触发 System::end 时 System 本体仍存活。
    std::vector<std::unique_ptr<ecs::System>> ownedSystems;
    std::vector<std::unique_ptr<ecs::Scene>> ownedScenes;
    ecs::Scene* scene=nullptr;
public:
    ~DemogameApplication()override = default;
    void init()override;
    void fixed_update(double deltaTime)override {
        scene->fixed_update(deltaTime);
    };
    void update(double deltaTime)override {
        scene->update(deltaTime);
    };
    void draw()override {
        scene->draw();
    };
};


#endif //GAMEENGINE_DEMOGAMEAPPLICATION_H
