#include "TestFramework.h"

#include "Physics3DComponents.h"
#include "Physics3DSystem.h"
#include "box3d/box3d.h"
#include "ecs/Util.h"
#include "ecs/util/TransformSceneUtil.h"

namespace {
    Entity makeBody3D(ecs::Scene& scene, glm::vec3 pos, b3BodyType type) {
        const Entity e = ecs::createEntity(&scene);
        ecs::setComponent(&scene, e, RigidBody3DComp{type});
        Transform3DComp tc{};
        tc.transform.position = pos;
        ecs::setComponent(&scene, e, tc);
        return e;
    }
}

TEST_CASE("physics3d/plugin is public System and applies initial position before body creation") {
    ecs::Scene scene;
    const Entity staticE = makeBody3D(scene, {12.0f, 34.0f, 56.0f}, b3_staticBody);

    Physics3DSystem system;
    // 若仍是私有继承这里会直接编译失败；挂载验证 public ecs::System 修复
    ecs::addSystem(&scene, &system, {});
    scene.init();

    scene.fixed_update(1.0 / 60.0);
    const auto pos = ecs::getComponentPtr<Transform3DComp>(&scene, staticE)->transform.position;
    CHECK_NEAR(pos.x, 12.0f, 1e-2);
    CHECK_NEAR(pos.y, 34.0f, 1e-2); // y 不被翻转
    CHECK_NEAR(pos.z, 56.0f, 1e-2);

    scene.end();
}

TEST_CASE("physics3d/plugin gravity direction shape creation and lifecycle are safe") {
    ecs::Scene scene;
    const Entity dynamicE = makeBody3D(scene, {0.0f, 100.0f, 0.0f}, b3_dynamicBody);
    const Entity noTransform = ecs::createEntity(&scene);
    ecs::setComponent(&scene, noTransform, RigidBody3DComp{b3_dynamicBody});

    Physics3DSystem system;
    ecs::addSystem(&scene, &system, {});
    scene.init();

    // 有效球体碰撞形状已创建、起始高度接近 100，在 -300 y 重力下 y 单调减小（向下）
    for (int i = 0; i < 8; ++i) scene.fixed_update(1.0 / 60.0);
    const auto pos = ecs::getComponentPtr<Transform3DComp>(&scene, dynamicE)->transform.position;
    CHECK_TRUE(pos.y < 100.0f);
    CHECK_TRUE(pos.y > 0.0f);

    ecs::destroyEntity(&scene, dynamicE);
    scene.fixed_update(1.0 / 60.0); // 已销毁实体安全跳过

    scene.end();
    scene.end();
    system.start();
    system.end();
}
