//
// Created by XL0002 on 2026/10/15.
//

#include "Physics3DSystem.h"

#include "Physics3DComponents.h"
#include "box3d/box3d.h"
#include "ecs/Util.h"
#include "ecs/util/TransformSceneUtil.h"

void Physics3DSystem::start() {
    end(); // 重复 start 前先清理旧 world

    b3WorldDef worldDef = b3DefaultWorldDef();
    worldDef.gravity = b3Vec3{gravityX, gravityY, gravityZ};
    worldId = b3CreateWorld(&worldDef);
    if (!b3World_IsValid(worldId)) {
        worldId = {};
        return;
    }

    for (const auto entity : ecs::getEntities<RigidBody3DComp>(scene)) {
        auto* rigidBodyComp = ecs::getComponentPtr<RigidBody3DComp>(scene, entity);
        auto* transformComp = ecs::getComponentPtr<Transform3DComp>(scene, entity);
        if (rigidBodyComp == nullptr || transformComp == nullptr) {
            continue;
        }

        b3BodyDef bodyDef = b3DefaultBodyDef();
        bodyDef.type = rigidBodyComp->bodyType;
        // 必须在 b3CreateBody 之前设置位置（原先在 create 后赋值导致所有刚体都建在 (0,0,0)）
        bodyDef.position = b3Vec3{
            transformComp->transform.position.x,
            transformComp->transform.position.y,
            transformComp->transform.position.z
        };
        const b3BodyId bodyId = b3CreateBody(worldId, &bodyDef);
        if (!b3Body_IsValid(bodyId)) {
            continue;
        }

        b3ShapeDef shapeDef = b3DefaultShapeDef();
        shapeDef.density = 1.0f;
        // 默认使用有效球体碰撞形状，替代原先 b3CreateMesh 空顶点网格可能导致的崩溃
        const float radius = rigidBodyComp->radius > 0.0f ? rigidBodyComp->radius : 50.0f;
        const b3Sphere sphere{b3Vec3{0.0f, 0.0f, 0.0f}, radius};
        b3CreateSphereShape(bodyId, &shapeDef, &sphere);

        bodyIds[entity] = bodyId;
    }
}

void Physics3DSystem::end() {
    if (b3World_IsValid(worldId)) {
        b3DestroyWorld(worldId);
    }
    worldId = {};
    bodyIds.clear();
}

void Physics3DSystem::fixed_update(double deltaTime) {
    if (!b3World_IsValid(worldId)) {
        return;
    }
    b3World_Step(worldId, static_cast<float>(deltaTime), 4);

    for (const auto entity : ecs::getEntities<RigidBody3DComp>(scene)) {
        const auto it = bodyIds.find(entity);
        if (it == bodyIds.end() || !b3Body_IsValid(it->second)) {
            continue;
        }
        auto* transformComp = ecs::getComponentPtr<Transform3DComp>(scene, entity);
        if (transformComp == nullptr) {
            continue;
        }
        const b3Vec3 position = b3Body_GetPosition(it->second);
        // 3D 物理世界与 Transform3D 同为 y 向上世界系，不再对 y 取负翻转（start 未取负，回写也不应取负）
        transformComp->transform.position = {position.x, position.y, position.z};
        // TODO: b3Body_GetRotation 四元数转 Transform3D 欧拉角后再写回（暂不抹除已有 rotation）
    }
}
