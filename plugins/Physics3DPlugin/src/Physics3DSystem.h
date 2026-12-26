//
// Created by XL0002 on 2026/10/15.
// 3D 物理系统（基于 box3d，随 Physics3DPlugin 插件提供）。
//

#ifndef GAMEENGINEQ_PHYSICS3DSYSTEM_H
#define GAMEENGINEQ_PHYSICS3DSYSTEM_H
#include <unordered_map>

#include "box3d/id.h"
#include "box3d/math_functions.h"
#include "ecs/Entity.h"
#include "ecs/System.h"

// 注意必须为 public 继承 ecs::System，才能作为 System 挂载到 Scene。
class Physics3DSystem : public ecs::System {
public:
    float gravityX = 0.0f;
    float gravityY = -300.0f;
    float gravityZ = 0.0f;

    void start() override;
    void end() override;
    void update(double deltaTime) override {}
    void fixed_update(double deltaTime) override;
    void draw() override {}

private:
    b3WorldId worldId{};
    std::unordered_map<Entity, b3BodyId> bodyIds;
};

#endif //GAMEENGINEQ_PHYSICS3DSYSTEM_H
