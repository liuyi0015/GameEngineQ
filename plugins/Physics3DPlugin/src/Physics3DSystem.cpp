//
// Created by XL0002 on 2026/10/15.
//

#include "Physics3DSystem.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include <glm/common.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>

#include "Physics3DComponents.h"
#include "box3d/box3d.h"
#include "box3d/collision.h"
#include "ecs/Util.h"
#include "ecs/BaseComponents.h"
#include "ecs/util/TransformSceneUtil.h"

b3Quat Physics3DSystem::eulerDegreesToB3Quat(const glm::vec3& degrees) {
    // 复用引擎自身的旋转矩阵构造，保证初始刚体朝向与渲染完全一致
    const glm::mat4 m = Transform3DUtil::matRotate(glm::radians(degrees));
    const glm::quat q = glm::normalize(glm::quat_cast(glm::mat3(m)));
    return b3Quat{{q.x, q.y, q.z}, q.w};
}

glm::vec3 Physics3DSystem::b3QuatToEulerDegrees(const b3Quat& b3q) {
    const glm::quat q = glm::normalize(glm::quat(b3q.s, b3q.v.x, b3q.v.y, b3q.v.z));
    const glm::mat3 m = glm::mat3_cast(q); // GLM 列优先：m[col][row]
    // R = Rz(z)*Ry(y)*Rx(x)（与 Transform3DUtil::matRotate 相同顺序）的解析反解：
    // R[2][0] = -sin(y) => m[0][2]；R[2][1] => m[1][2]；R[2][2] => m[2][2]；R[1][0] => m[0][1]
    const float y = std::asin(std::clamp(-m[0][2], -1.0f, 1.0f));
    const float x = std::atan2(m[1][2], m[2][2]);
    const float z = std::atan2(m[0][1], m[0][0]);
    return glm::degrees(glm::vec3(x, y, z));
}

void Physics3DSystem::start() {
    end(); // 重复 start 前先清理旧 world

    b3WorldDef worldDef = b3DefaultWorldDef();
    worldDef.gravity = b3Vec3{gravityX, gravityY, gravityZ};
    worldId = b3CreateWorld(&worldDef);
    if (!b3World_IsValid(worldId)) {
        worldId = {};
        return;
    }
    syncBodies(); // 立即建齐当前场景刚体，便于切场景后第一帧即可施力
}

void Physics3DSystem::end() {
    if (b3World_IsValid(worldId)) {
        b3DestroyWorld(worldId);
    }
    worldId = {};
    bodyIds.clear();
}

void Physics3DSystem::syncBodies() {
    if (!b3World_IsValid(worldId)) {
        return;
    }

    // 1) 立即销毁：实体已销毁（destroyEntity 立即移出 aliveEntities）或已移除刚体组件
    std::vector<Entity> stale;
    for (const auto& [entity, bodyId] : bodyIds) {
        const bool alive = scene != nullptr && ecs::isEntityAlive(scene, entity);
        if (!alive || ecs::getComponentPtr<RigidBody3DComp>(scene, entity) == nullptr ||
            !b3Body_IsValid(bodyId)) {
            stale.push_back(entity);
        }
    }
    for (Entity entity : stale) {
        auto it = bodyIds.find(entity);
        if (it != bodyIds.end()) {
            if (b3Body_IsValid(it->second)) {
                b3DestroyBody(it->second);
            }
            bodyIds.erase(it);
        }
    }

    // 2) 为尚未建刚体的新增 RigidBody3DComp 实体创建刚体（要求同时挂 Transform3DComp，缺 Transform 显式跳过）
    for (Entity entity : ecs::getEntities<RigidBody3DComp>(scene)) {
        if (bodyIds.find(entity) == bodyIds.end()) {
            createBodyForEntity(entity);
        }
    }
}

b3BodyId Physics3DSystem::createBodyForEntity(Entity entity) {
    if (!b3World_IsValid(worldId)) {
        return b3BodyId{};
    }
    auto* rb = ecs::getComponentPtr<RigidBody3DComp>(scene, entity);
    auto* transformComp = ecs::getComponentPtr<Transform3DComp>(scene, entity);
    if (rb == nullptr || transformComp == nullptr) {
        return b3BodyId{};
    }

    b3BodyDef bodyDef = b3DefaultBodyDef();
    bodyDef.type = rb->bodyType;
    bodyDef.position = b3Vec3{
        transformComp->transform.position.x,
        transformComp->transform.position.y,
        transformComp->transform.position.z
    };
    bodyDef.rotation = eulerDegreesToB3Quat(transformComp->transform.rotation);
    bodyDef.linearDamping = rb->linearDamping;
    bodyDef.angularDamping = rb->angularDamping;

    const b3BodyId bodyId = b3CreateBody(worldId, &bodyDef);
    if (!b3Body_IsValid(bodyId)) {
        return b3BodyId{};
    }

    b3ShapeDef shapeDef = b3DefaultShapeDef();
    shapeDef.baseMaterial.friction = std::max(0.0f, rb->friction);
    shapeDef.baseMaterial.restitution = std::clamp(rb->restitution, 0.0f, 1.0f);

    const glm::vec3 scale = glm::max(transformComp->transform.scale, glm::vec3(1e-4f));
    float volume = 1.0f;
    const auto* compound = ecs::getComponentPtr<CompoundShape3DComp>(scene, entity);
    if (compound != nullptr && !compound->boxes.empty()) {
        volume = 0.0f;
        for (const auto& part : compound->boxes) {
            const glm::vec3 half = glm::max(part.halfExtents * scale, glm::vec3(1e-4f));
            volume += 8.0f * half.x * half.y * half.z;
        }
        shapeDef.density = rb->mass > 0.0f ? std::max(rb->mass / std::max(volume, 1e-6f), 1e-4f) : 1.0f;
        for (const auto& part : compound->boxes) {
            const glm::vec3 half = glm::max(part.halfExtents * scale, glm::vec3(1e-4f));
            const glm::vec3 center = part.center * scale;
            const b3BoxHull box = b3MakeOffsetBoxHull(half.x, half.y, half.z, b3Vec3{center.x, center.y, center.z});
            b3CreateHullShape(bodyId, &shapeDef, &box.base);
        }
    } else if (rb->shape == PhysicsShape3D::Box) {
        const glm::vec3 half = glm::max(rb->halfExtents * scale, glm::vec3(1e-4f));
        const b3BoxHull box = b3MakeBoxHull(half.x, half.y, half.z);
        volume = 8.0f * half.x * half.y * half.z;
        shapeDef.density = rb->mass > 0.0f ? std::max(rb->mass / volume, 1e-4f) : 1.0f;
        b3CreateHullShape(bodyId, &shapeDef, &box.base);
    } else {
        const float radius = std::max(rb->radius * scale.x, 1e-4f);
        const b3Sphere sphere{b3Vec3{0.0f, 0.0f, 0.0f}, radius};
        volume = (4.0f / 3.0f) * 3.14159265358979323846f * radius * radius * radius;
        shapeDef.density = rb->mass > 0.0f ? std::max(rb->mass / volume, 1e-4f) : 1.0f;
        b3CreateSphereShape(bodyId, &shapeDef, &sphere);
    }

    bodyIds[entity] = bodyId;
    return bodyId;
}

b3BodyId Physics3DSystem::findBodyForControl(Entity entity) {
    if (!b3World_IsValid(worldId) || scene == nullptr || !ecs::isEntityAlive(scene, entity)) {
        return b3BodyId{};
    }
    if (const auto it = bodyIds.find(entity); it != bodyIds.end() && b3Body_IsValid(it->second)) {
        return it->second;
    }
    // 尚未创建（例如本帧新建实体后当帧发射）：立即创建使其即时生效
    return createBodyForEntity(entity);
}

bool Physics3DSystem::removeBody(Entity entity) {
    const auto it = bodyIds.find(entity);
    if (it == bodyIds.end()) return false;
    if (b3Body_IsValid(it->second)) {
        b3DestroyBody(it->second);
    }
    bodyIds.erase(it);
    return true;
}

bool Physics3DSystem::applyImpulse(Entity entity, const glm::vec3& impulse) {
    const b3BodyId id = findBodyForControl(entity);
    if (!b3Body_IsValid(id)) return false;
    b3Body_ApplyLinearImpulseToCenter(id, b3Vec3{impulse.x, impulse.y, impulse.z}, true);
    return true;
}

bool Physics3DSystem::applyForceToCenter(Entity entity, const glm::vec3& force) {
    const b3BodyId id = findBodyForControl(entity);
    if (!b3Body_IsValid(id)) return false;
    b3Body_ApplyForceToCenter(id, b3Vec3{force.x, force.y, force.z}, true);
    return true;
}

bool Physics3DSystem::setLinearVelocity(Entity entity, const glm::vec3& velocity) {
    const b3BodyId id = findBodyForControl(entity);
    if (!b3Body_IsValid(id)) return false;
    b3Body_SetLinearVelocity(id, b3Vec3{velocity.x, velocity.y, velocity.z});
    return true;
}

bool Physics3DSystem::setAngularVelocity(Entity entity, const glm::vec3& angularVelocityRad) {
    const b3BodyId id = findBodyForControl(entity);
    if (!b3Body_IsValid(id)) return false;
    b3Body_SetAngularVelocity(id, b3Vec3{angularVelocityRad.x, angularVelocityRad.y, angularVelocityRad.z});
    return true;
}

bool Physics3DSystem::setKinematicTarget(Entity entity, const glm::vec3& position, const glm::vec3& rotation) {
    const auto* rb = ecs::getComponentPtr<RigidBody3DComp>(scene, entity);
    if (rb == nullptr || rb->bodyType != b3_kinematicBody) return false;
    if (!b3Body_IsValid(findBodyForControl(entity))) return false;
    ecs::setComponent<KinematicTarget3DComp>(scene, entity, KinematicTarget3DComp{position, rotation});
    return true;
}

bool Physics3DSystem::setGravityScale(Entity entity, float gravityScale) {
    const b3BodyId id = findBodyForControl(entity);
    if (!b3Body_IsValid(id)) return false;
    b3Body_SetGravityScale(id, gravityScale);
    return true;
}

bool Physics3DSystem::applyGrabSpring(Entity entity, const glm::vec3& targetPosition, double deltaTime) {
    const b3BodyId id = findBodyForControl(entity);
    if (!b3Body_IsValid(id) || b3Body_GetType(id) != b3_dynamicBody) return false;
    const b3Pos p = b3Body_GetPosition(id);
    const b3Vec3 v = b3Body_GetLinearVelocity(id);
    const glm::vec3 error = targetPosition - glm::vec3{p.x, p.y, p.z};
    glm::vec3 acceleration = error * 55.0f - glm::vec3{v.x, v.y, v.z} * 12.0f;
    const float accelerationLength = glm::length(acceleration);
    if (accelerationLength > 55.0f) acceleration *= 55.0f / accelerationLength;
    const float mass = std::max(0.001f, b3Body_GetMass(id));
    const glm::vec3 force = acceleration * mass;
    b3Body_ApplyForceToCenter(id, b3Vec3{force.x, force.y, force.z}, true);
    const b3Vec3 av = b3Body_GetAngularVelocity(id);
    const float angularKeep = std::exp(-8.0f * static_cast<float>(deltaTime));
    b3Body_SetAngularVelocity(id, b3Vec3{av.x * angularKeep, av.y * angularKeep, av.z * angularKeep});
    return true;
}

glm::vec3 Physics3DSystem::getLinearVelocity(Entity entity) const {
    if (!b3World_IsValid(worldId)) return glm::vec3(0.0f);
    const auto it = bodyIds.find(entity);
    if (it == bodyIds.end() || !b3Body_IsValid(it->second)) return glm::vec3(0.0f);
    const b3Vec3 v = b3Body_GetLinearVelocity(it->second);
    return {v.x, v.y, v.z};
}

bool Physics3DSystem::hasBody(Entity entity) const {
    const auto it = bodyIds.find(entity);
    return it != bodyIds.end() && b3Body_IsValid(it->second);
}

void Physics3DSystem::fixed_update(double deltaTime) {
    if (!b3World_IsValid(worldId)) {
        return;
    }
    syncBodies();
    for (const Entity entity : ecs::getEntities<KinematicTarget3DComp>(scene)) {
        const auto* rb = ecs::getComponentPtr<RigidBody3DComp>(scene, entity);
        const auto* target = ecs::getComponentPtr<KinematicTarget3DComp>(scene, entity);
        const auto it = bodyIds.find(entity);
        if (rb == nullptr || rb->bodyType != b3_kinematicBody || target == nullptr ||
            it == bodyIds.end() || !b3Body_IsValid(it->second)) continue;
        const b3WorldTransform transform{
            b3Vec3{target->position.x, target->position.y, target->position.z},
            eulerDegreesToB3Quat(target->rotation)};
        b3Body_SetTargetTransform(it->second, transform, static_cast<float>(deltaTime), true);
    }
    b3World_Step(worldId, static_cast<float>(deltaTime), 4);

    // 仅回写动态刚体（静态刚体不被物理步进改变位置；kinematic 由逻辑驱动）
    for (const auto entity : ecs::getEntities<RigidBody3DComp>(scene)) {
        const auto* rb = ecs::getComponentPtr<RigidBody3DComp>(scene, entity);
        auto* transformComp = ecs::getComponentPtr<Transform3DComp>(scene, entity);
        if (rb == nullptr || rb->bodyType != b3_dynamicBody || transformComp == nullptr) {
            continue;
        }
        const auto it = bodyIds.find(entity);
        if (it == bodyIds.end() || !b3Body_IsValid(it->second)) {
            continue;
        }
        const b3Pos position = b3Body_GetPosition(it->second);
        transformComp->transform.position = {position.x, position.y, position.z};
        const b3Quat rotation = b3Body_GetRotation(it->second);
        transformComp->transform.rotation = b3QuatToEulerDegrees(rotation);
    }
}
