//
// Created by XL0002 on 2026/7/21.
// 2D 物理系统（基于 box2d，随 Physics2DPlugin 插件提供）。
//

#ifndef GAMEENGINE_PHYSICS2DSYSTEM_H
#define GAMEENGINE_PHYSICS2DSYSTEM_H

#include <unordered_map>

#include "ecs/Entity.h"
#include "ecs/System.h"
#include "box2d/id.h"
#include "box2d/types.h"

class Physics2DSystem : public ecs::System {
public:
    float gravityX = 0.0f;
    float gravityY = -300.0f; // 保持原默认重力数值

    void start() override;
    void end() override;
    void update(double deltaTime) override {}
    void fixed_update(double deltaTime) override;
    void draw() override {}

    // 查找实体对应刚体 id；未创建（实体已销毁或缺 Transform）时返回无效句柄，不污染 map。
    b2BodyId getBodyIdsByEntity(Entity entity);
    void setVelocity(Entity entity, b2Vec2 vel);

private:
    b2WorldId worldId{};
    std::unordered_map<Entity, b2BodyId> bodyIds;
};

#endif //GAMEENGINE_PHYSICS2DSYSTEM_H
