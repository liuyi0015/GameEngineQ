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
#include "glm/vec3.hpp"

struct RigidBody3DComp;

// 注意必须为 public 继承 ecs::System，才能作为 System 挂载到 Scene。
// 显式同步语义：
// - start 时立即为当前所有刚体组件实体创建 box3d 刚体；
// - 每次 fixed_update 步进前先同步差集：新挂 RigidBody3DComp 的实体立即建刚体，
//   实体被 ecs::destroyEntity 销毁或移除 RigidBody3DComp 时立即 b3DestroyBody（不留隐形碰撞墙）；
// - 步进后将动态刚体的世界位置与旋转写回 Transform3DComp（旋转按引擎 Rz*Ry*Rx 欧拉顺序精确对应）。
class Physics3DSystem : public ecs::System {
public:
    float gravityX = 0.0f;
    float gravityY = -9.81f; // 默认地球重力（米/秒²）
    float gravityZ = 0.0f;

    void start() override;
    void end() override;
    void update(double deltaTime) override {}
    void fixed_update(double deltaTime) override;
    void draw() override {}

    // 显式刚体控制接口：若实体已挂 RigidBody3DComp + Transform3DComp 但尚未建 body，会立即建 body 使本帧冲量生效。
    // 实体无刚体组件或创建失败时返回 false / 零向量，不抛异常打断游戏逻辑。
    // 当刻立即销毁指定实体的 box3d 刚体（幂等），用于游戏逻辑销毁实体后需立即清掉碰撞体而不等下次物理步的场景。
    bool removeBody(Entity entity);
    bool applyImpulse(Entity entity, const glm::vec3& impulse);
    bool applyForceToCenter(Entity entity, const glm::vec3& force);
    bool setLinearVelocity(Entity entity, const glm::vec3& velocity);
    bool setAngularVelocity(Entity entity, const glm::vec3& angularVelocityRad);
    bool setKinematicTarget(Entity entity, const glm::vec3& position, const glm::vec3& rotation);
    bool setGravityScale(Entity entity, float gravityScale);
    // 第一人称手持：保持动态刚体与碰撞，用限幅弹簧加速度把物体拉向手持点。
    bool applyGrabSpring(Entity entity, const glm::vec3& targetPosition, double deltaTime);
    glm::vec3 getLinearVelocity(Entity entity) const;
    bool hasBody(Entity entity) const;

    // 引擎欧拉角（度，Rz*Ry*Rx 顺序，与 Transform3DUtil::matRotate 一致）与 box3d 四元数互转（公开供单测与工具使用）。
    static b3Quat eulerDegreesToB3Quat(const glm::vec3& degrees);
    static glm::vec3 b3QuatToEulerDegrees(const b3Quat& quat);

private:
    b3WorldId worldId{};
    std::unordered_map<Entity, b3BodyId> bodyIds;

    void syncBodies();
    b3BodyId createBodyForEntity(Entity entity);
    b3BodyId findBodyForControl(Entity entity);
};

#endif //GAMEENGINEQ_PHYSICS3DSYSTEM_H
