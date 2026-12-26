#ifndef GAMEENGINEQ_PHYSICSSANDBOXSCENE_H
#define GAMEENGINEQ_PHYSICSSANDBOXSCENE_H

#include <vector>

#include "ecs/Scene.h"
#include "ecs/System.h"
#include "ecs/Entity.h"
#include "Physics3DSystem.h"

class SdlGpuRenderSystem;
class CameraControlSystem;

// 物理试验场逻辑系统：左键/空格发射弹力球，R 键立即销毁并重建积木塔。
// 由 DemogameApplication 的 ownedSystems 统一持有（与引擎其他 System 生命周期约定一致）。
class PhysicsCannonSystem : public ecs::System {
public:
    PhysicsCannonSystem(Physics3DSystem* physics, Entity cameraEntity);

    void start() override;
    void end() override;
    void update(double deltaTime) override;
    void fixed_update(double deltaTime) override {}
    void draw() override {}

    void rebuildSceneBodies(); // 立即清理旧积木/球并重搭塔（R 键调用）

private:
    friend class PhysicsSandboxScene;
    Physics3DSystem* physics; // 非拥有，生命周期由 Application 管理
    Entity cameraEntity;
    size_t mouseSubscribeId = 0;
    bool fireRequested = false;
    std::vector<Entity> dynamicEntities; // 塔积木 + 发射球的实体 id（非塔静态物不在内）

    void fireBall();
    void clearDynamicBodies();
};

class PhysicsSandboxScene : public ecs::Scene {
public:
    PhysicsSandboxScene(PhysicsCannonSystem* cannonSystem,
                        Physics3DSystem* physicsSystem,
                        SdlGpuRenderSystem* renderSystem,
                        CameraControlSystem* cameraControlSystem,
                        Entity& outCameraEntity);
    ~PhysicsSandboxScene();
};

#endif //GAMEENGINEQ_PHYSICSSANDBOXSCENE_H
