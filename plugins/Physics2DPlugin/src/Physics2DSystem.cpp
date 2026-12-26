//
// Created by XL0002 on 2026/7/21.
//

#include "Physics2DSystem.h"

#include <cmath>

#include "PhysicsComponents.h"
#include "box2d/box2d.h"
#include "ecs/BaseComponents.h"
#include "ecs/Util.h"
#include "ecs/util/TransformSceneUtil.h"

void Physics2DSystem::start() {
    // 支持场景切换/重启重复 start：先清理旧 world 与映射。
    end();

    b2WorldDef worldDef = b2DefaultWorldDef();
    worldDef.gravity = b2Vec2{gravityX, gravityY};
    worldId = b2CreateWorld(&worldDef);
    if (!b2World_IsValid(worldId)) {
        worldId = {};
        return;
    }

    for (const auto entity : ecs::getEntities<RigidBody2DComp>(scene)) {
        auto* rigidBodyComp = ecs::getComponentPtr<RigidBody2DComp>(scene, entity);
        auto* transformComp = ecs::getComponentPtr<Transform2DComp>(scene, entity);
        if (rigidBodyComp == nullptr || transformComp == nullptr) {
            continue; // 缺 Transform 的实体跳过创建刚体，不 assert 崩溃
        }
        b2BodyDef bodyDef = b2DefaultBodyDef();
        bodyDef.type = rigidBodyComp->type;
        // 屏幕坐标的 y 轴相反（保持原 2D 转换约定）
        bodyDef.position = b2Vec2{transformComp->transform.position.x, -transformComp->transform.position.y};

        const b2BodyId bodyId = b2CreateBody(worldId, &bodyDef);
        if (!b2Body_IsValid(bodyId)) {
            continue;
        }
        b2ShapeDef shapeDef = b2DefaultShapeDef();
        shapeDef.density = 1.0f;
        const b2Polygon box = b2MakeBox(50.0f, 50.0f);
        b2CreatePolygonShape(bodyId, &shapeDef, &box);
        bodyIds[entity] = bodyId;
    }
}

void Physics2DSystem::end() {
    if (b2World_IsValid(worldId)) {
        b2DestroyWorld(worldId); // 销毁 world 会自动销毁其全部 body 与 shape
    }
    worldId = {};
    bodyIds.clear();
}

void Physics2DSystem::fixed_update(double deltaTime) {
    if (!b2World_IsValid(worldId)) {
        return;
    }
    b2World_Step(worldId, static_cast<float>(deltaTime), 4);

    for (const auto entity : ecs::getEntities<RigidBody2DComp>(scene)) {
        const auto it = bodyIds.find(entity);
        if (it == bodyIds.end() || !b2Body_IsValid(it->second)) {
            continue; // 未创建或已失效的刚体不处理（不用 operator[] 往 map 插入空句柄）
        }
        auto* transformComp = ecs::getComponentPtr<Transform2DComp>(scene, entity);
        if (transformComp == nullptr) {
            continue;
        }
        const b2BodyId bodyId = it->second;
        const b2Vec2 position = b2Body_GetPosition(bodyId);
        const b2Rot rotation = b2Body_GetRotation(bodyId);
        transformComp->transform.position = {position.x, -position.y};
        transformComp->transform.rotation = atan2f(rotation.s, rotation.c);
    }
}

b2BodyId Physics2DSystem::getBodyIdsByEntity(Entity entity) {
    const auto it = bodyIds.find(entity);
    return it != bodyIds.end() ? it->second : b2BodyId{};
}

void Physics2DSystem::setVelocity(Entity entity, b2Vec2 vel) {
    const auto it = bodyIds.find(entity);
    if (it != bodyIds.end() && b2Body_IsValid(it->second)) {
        b2Body_SetLinearVelocity(it->second, vel);
    }
}
