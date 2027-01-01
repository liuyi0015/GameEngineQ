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

#include "transform/transform3d/Transform3DUtil.h"
#include <cmath>
#include <glm/trigonometric.hpp>

TEST_CASE("physics3d/box body collides with static ground without penetration and friction/restitution apply") {
    Physics3DSystem system;
    ecs::Scene scene;
    // 静态地面：scale (20,1,20)，中心在 (0,-0.5,0)，顶面恰好 y=0
    Entity ground = ecs::createEntity(&scene);
    RigidBody3DComp groundRb{};
    groundRb.bodyType = b3_staticBody;
    groundRb.shape = PhysicsShape3D::Box;
    groundRb.halfExtents = {0.5f, 0.5f, 0.5f};
    ecs::setComponent(&scene, ground, groundRb);
    ecs::setComponent(&scene, ground, Transform3DComp{{{0, -0.5f, 0}, {0, 0, 0}, {20, 1, 20}}});

    // 动态盒子从 y=5 自由落体到顶面 y=0 的地面，静止后中心 y 应约为半高 0.5
    Entity box = ecs::createEntity(&scene);
    RigidBody3DComp boxRb{};
    boxRb.bodyType = b3_dynamicBody;
    boxRb.shape = PhysicsShape3D::Box;
    boxRb.halfExtents = {0.5f, 0.5f, 0.5f};
    boxRb.mass = 2.0f;
    ecs::setComponent(&scene, box, boxRb);
    ecs::setComponent(&scene, box, Transform3DComp{{{0, 5, 0}, {0, 0, 0}, {1, 1, 1}}});

    ecs::addSystem(&scene, &system, {});
    scene.init();
    for (int i = 0; i < 180; ++i) scene.fixed_update(1.0 / 60.0);

    const auto pos = ecs::getComponentPtr<Transform3DComp>(&scene, box)->transform.position;
    CHECK_NEAR(pos.y, 0.5f, 0.05f);
    CHECK_TRUE(pos.y > 0.4f);
    // 3) 显式 removeBody：即使不跑 fixed_update 也能当刻立即销毁刚体
    Entity wall2 = ecs::createEntity(&scene);
    RigidBody3DComp wall2Rb{};
    wall2Rb.bodyType = b3_staticBody;
    wall2Rb.shape = PhysicsShape3D::Box;
    ecs::setComponent(&scene, wall2, wall2Rb);
    ecs::setComponent(&scene, wall2, Transform3DComp{{{0, 2, 0}, {0, 0, 0}, {1, 1, 1}}});
    scene.fixed_update(1.0 / 60.0);
    CHECK_TRUE(system.hasBody(wall2));
    CHECK_TRUE(system.removeBody(wall2));
    CHECK_FALSE(system.hasBody(wall2));
    scene.fixed_update(1.0 / 60.0); // removeBody 后 syncBodies 不会重复销毁或重建（实体无变动？实体仍有组件且存活）
    scene.end();
}

TEST_CASE("physics3d/quaternion euler round trip matches Transform3DUtil::matRotate") {
    unsigned int seed = 12345u;
    auto nextAngle = [&seed]() {
        seed = seed * 1664525u + 1013904223u;
        return -75.0f + static_cast<float>((seed >> 8) & 0xFFFF) / 65535.0f * 150.0f;
    };
    for (int i = 0; i < 200; ++i) {
        const glm::vec3 deg(nextAngle(), nextAngle(), nextAngle());
        const b3Quat q = Physics3DSystem::eulerDegreesToB3Quat(deg);
        const glm::vec3 degBack = Physics3DSystem::b3QuatToEulerDegrees(q);
        const glm::mat4 m1 = Transform3DUtil::matRotate(glm::radians(deg));
        const glm::mat4 m2 = Transform3DUtil::matRotate(glm::radians(degBack));
        for (int c = 0; c < 4; ++c) {
            for (int r = 0; r < 4; ++r) {
                CHECK_NEAR(m1[c][r], m2[c][r], 1e-3);
            }
        }
    }
}

TEST_CASE("physics3d/rotation writes back to Transform3D and impulse creates body immediately") {
    Physics3DSystem system;
    ecs::Scene scene;
    ecs::addSystem(&scene, &system, {});
    scene.init(); // start 时世界已创建

    Entity ball = ecs::createEntity(&scene);
    RigidBody3DComp rb{};
    rb.radius = 0.5f;
    ecs::setComponent(&scene, ball, rb);
    ecs::setComponent(&scene, ball, Transform3DComp{{{0, 50, 0}, {0, 0, 0}, {1, 1, 1}}});

    // 实体在 start 之后创建，直接施加线速度/角速度应立即建 body 并生效（无需等下一帧）
    CHECK_FALSE(system.hasBody(ball));
    CHECK_TRUE(system.setLinearVelocity(ball, {5.0f, 0.0f, 0.0f}));
    CHECK_TRUE(system.hasBody(ball));
    CHECK_TRUE(system.setAngularVelocity(ball, {4.0f, 0.0f, 0.0f}));

    for (int i = 0; i < 12; ++i) scene.fixed_update(1.0 / 60.0);
    const auto& t = ecs::getComponentPtr<Transform3DComp>(&scene, ball)->transform;
    CHECK_TRUE(t.position.x > 0.5f);
    CHECK_TRUE(std::abs(t.rotation.x) > 5.0f); // 角速度旋转已写回欧拉角（角度制）
    CHECK_NEAR(system.getLinearVelocity(ball).x, 5.0f, 0.3f);
    scene.end();
}

TEST_CASE("physics3d/destroyEntity immediately removes physics collider (no ghost wall)") {
    Physics3DSystem system;
    ecs::Scene scene;
    Entity wall = ecs::createEntity(&scene);
    RigidBody3DComp wallRb{};
    wallRb.bodyType = b3_staticBody;
    wallRb.shape = PhysicsShape3D::Box;
    wallRb.halfExtents = {2.0f, 2.0f, 0.5f}; // 4m 宽、1m 厚、4m 高
    ecs::setComponent(&scene, wall, wallRb);
    ecs::setComponent(&scene, wall, Transform3DComp{{{0, 2, 0}, {0, 0, 0}, {1, 1, 1}}});

    ecs::addSystem(&scene, &system, {});
    scene.init();

    auto launchBall = [&]() {
        Entity ball = ecs::createEntity(&scene);
        RigidBody3DComp rb{};
        rb.radius = 0.5f;
        rb.linearDamping = 0.0f;
        rb.restitution = 0.0f;
        ecs::setComponent(&scene, ball, rb);
        ecs::setComponent(&scene, ball, Transform3DComp{{{0, 2, -8.0f}, {0, 0, 0}, {1, 1, 1}}});
        scene.fixed_update(1.0 / 60.0); // 同步创建球刚体
        CHECK_TRUE(system.setLinearVelocity(ball, {0.0f, 0.0f, 25.0f}));
        return ball;
    };

    Entity ball1 = launchBall();
    for (int i = 0; i < 40; ++i) scene.fixed_update(1.0 / 60.0);
    const float blockedZ = ecs::getComponentPtr<Transform3DComp>(&scene, ball1)->transform.position.z;
    CHECK_TRUE(blockedZ < -0.5f);
    ecs::destroyEntity(&scene, wall);
    scene.fixed_update(1.0 / 60.0); // 物理系统执行时同步清理被销毁实体的刚体
    CHECK_FALSE(system.hasBody(wall));
    Entity ball2 = launchBall();
    for (int i = 0; i < 40; ++i) scene.fixed_update(1.0 / 60.0);
    const float passZ = ecs::getComponentPtr<Transform3DComp>(&scene, ball2)->transform.position.z;
    CHECK_TRUE(passZ > 5.0f);
    scene.end();
}

TEST_CASE("physics3d/compound kinematic tray carries a loose dynamic box") {
    Physics3DSystem system;
    ecs::Scene scene;
    ecs::addSystem(&scene, &system, {});
    scene.init();

    const Entity tray = ecs::createEntity(&scene);
    RigidBody3DComp trayRb{};
    trayRb.bodyType = b3_kinematicBody;
    trayRb.shape = PhysicsShape3D::Box;
    trayRb.friction = 0.8f;
    ecs::setComponent(&scene, tray, trayRb);
    ecs::setComponent(&scene, tray, Transform3DComp{{{0, 2, 0}, {0, 0, 0}, {1, 1, 1}}});
    CompoundShape3DComp compound;
    compound.boxes = {
        {{0, -0.10f, 0}, {0.50f, 0.025f, 0.30f}},
        {{-0.48f, 0, 0}, {0.025f, 0.10f, 0.30f}},
        {{0.48f, 0, 0}, {0.025f, 0.10f, 0.30f}}
    };
    ecs::setComponent(&scene, tray, compound);

    const Entity item = ecs::createEntity(&scene);
    RigidBody3DComp itemRb{};
    itemRb.bodyType = b3_dynamicBody;
    itemRb.shape = PhysicsShape3D::Box;
    itemRb.halfExtents = {0.05f, 0.05f, 0.05f};
    itemRb.mass = 0.1f;
    itemRb.friction = 0.6f;
    ecs::setComponent(&scene, item, itemRb);
    ecs::setComponent(&scene, item, Transform3DComp{{{0, 2.0f, 0}, {0, 0, 0}, {1, 1, 1}}});

    for (int i = 0; i <= 90; ++i) {
        CHECK_TRUE(system.setKinematicTarget(tray, {i * 0.005f, 2.0f, 0.0f}, {0, 0, 0}));
        scene.fixed_update(1.0 / 60.0);
    }
    const auto pos = ecs::getComponentPtr<Transform3DComp>(&scene, item)->transform.position;
    CHECK_NEAR(pos.y, 1.975f, 0.04f); // 盒底落在复合托盘的偏移底板上，而不是实体原点或实心大盒上
    CHECK_TRUE(pos.x > 0.30f);        // 运动学目标产生真实速度，摩擦带动松散盒子跟随

    CHECK_TRUE(system.setGravityScale(item, 0.0f));
    for (int i = 0; i < 90; ++i) {
        CHECK_TRUE(system.applyGrabSpring(item, {0.45f, 2.6f, 0.0f}, 1.0 / 60.0));
        scene.fixed_update(1.0 / 60.0);
    }
    const auto heldPos = ecs::getComponentPtr<Transform3DComp>(&scene, item)->transform.position;
    CHECK_TRUE(heldPos.y > 2.35f); // 手持弹簧把动态刚体抬离托盘，物体并未改成静态/纯视觉子节点
    CHECK_TRUE(system.setGravityScale(item, 1.0f));
    scene.end();
}
