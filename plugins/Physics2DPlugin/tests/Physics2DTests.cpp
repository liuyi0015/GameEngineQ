#include "TestFramework.h"

#include "Physics2DSystem.h"
#include "PhysicsComponents.h"
#include "box2d/box2d.h"
#include "ecs/Util.h"
#include "ecs/util/TransformSceneUtil.h"

namespace {
    Entity makeBody2D(ecs::Scene& scene, float x, float y, b2BodyType type) {
        const Entity e = ecs::createEntity(&scene);
        ecs::setComponent(&scene, e, RigidBody2DComp{type});
        Transform2DComp tc{};
        tc.transform.position = {x, y};
        ecs::setComponent(&scene, e, tc);
        return e;
    }
}

TEST_CASE("physics2d/plugin creates bodies in non-zero positions and steps gravity") {
    ecs::Scene scene;
    const Entity e = makeBody2D(scene, 10.0f, 100.0f, b2_dynamicBody);

    Physics2DSystem system;
    ecs::addSystem(&scene, &system, {});
    scene.init();

    const b2BodyId bodyId = system.getBodyIdsByEntity(e);
    CHECK_TRUE(b2Body_IsValid(bodyId));
    CHECK_NEAR(b2Body_GetPosition(bodyId).x, 10.0f, 1e-3);
    CHECK_NEAR(b2Body_GetPosition(bodyId).y, -100.0f, 1e-3); // 屏幕 y 取负映射约定

    // 重力作用下屏幕 y 持续下落增大，x 保持
    for (int i = 0; i < 10; ++i) scene.fixed_update(1.0 / 60.0);
    const float yAfter = ecs::getComponentPtr<Transform2DComp>(&scene, e)->transform.position.y;
    CHECK_TRUE(yAfter > 100.0f);
    CHECK_NEAR(ecs::getComponentPtr<Transform2DComp>(&scene, e)->transform.position.x, 10.0f, 1e-2);

    system.setVelocity(e, b2Vec2{100.0f, 0.0f});
    scene.fixed_update(1.0 / 60.0);
    CHECK_TRUE(ecs::getComponentPtr<Transform2DComp>(&scene, e)->transform.position.x > 10.0f);

    scene.end();
}

TEST_CASE("physics2d/plugin handles missing transform destroyed entities and restart safely") {
    ecs::Scene scene;
    const Entity moving = makeBody2D(scene, 0.0f, 50.0f, b2_dynamicBody);
    const Entity noTransform = ecs::createEntity(&scene);
    ecs::setComponent(&scene, noTransform, RigidBody2DComp{b2_dynamicBody});

    Physics2DSystem system;
    ecs::addSystem(&scene, &system, {});
    scene.init();

    CHECK_FALSE(b2Body_IsValid(system.getBodyIdsByEntity(noTransform))); // 未创建返回无效 id 且不污染 map
    system.setVelocity(noTransform, b2Vec2{1.0f, 1.0f});                 // 安全忽略

    ecs::destroyEntity(&scene, moving); // 运行中途销毁带刚体实体
    scene.fixed_update(1.0 / 60.0);     // 不应访问已失效刚体

    scene.end();
    scene.end(); // end 幂等

    // 手动重启 start/end 验证 worldId 与 bodyIds 已正确清理
    system.start();
    scene.fixed_update(1.0 / 60.0);
    system.end();
}
