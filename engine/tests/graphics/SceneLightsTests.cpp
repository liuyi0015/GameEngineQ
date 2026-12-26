#include "TestFramework.h"

#include <cmath>
#include <stdexcept>

#include "ecs/Scene.h"
#include "ecs/Util.h"
#include "ecs/BaseComponents.h"
#include "ecs/comps/LightComponents.h"
#include "ecs/util/TransformSceneUtil.h"
#include "ecs/systems/render-chain/SceneLights.h"

namespace {
    Entity makePointLight(ecs::Scene* scene, const glm::vec3& pos, const glm::vec3& color, float range = 20.0f) {
        Entity e = ecs::createEntity(scene);
        ecs::setComponent<Transform3DComp>(scene, e, Transform3DComp{{{pos.x, pos.y, pos.z}, {0, 0, 0}, {1, 1, 1}}});
        PointLightComp l{};
        l.color = color;
        l.range = range;
        ecs::setComponent<PointLightComp>(scene, e, l);
        return e;
    }
}

TEST_CASE("graphics/SceneLights empty scene and fallback directional light") {
    ecs::Scene scene;
    const auto u = collectSceneLightsUniform(&scene);
    CHECK_NEAR(u.cameraPosCount.w, 0.0f, 1e-5f);
    const GpuLightData fb = makeFallbackDirectionalLight();
    CHECK_NEAR(fb.directionType.w, 0.0f, 1e-5f);
    CHECK_NEAR(glm::length(glm::vec2(fb.directionType.x, fb.directionType.y)) > 0.1f ? 1.0 : 0.0, 1.0, 1e-4);
    CHECK_EQ(sizeof(SceneLightsUniform), 64u + 16u * 64u);
}

TEST_CASE("graphics/SceneLights collects point lights sorted by entity id with world position from hierarchy") {
    ecs::Scene scene;
    Entity parent = ecs::createEntity(&scene);
    Transform3DComp parentT{};
    parentT.transform.position = {10.0f, 0.0f, 0.0f};
    parentT.transform.scale = {2.0f, 2.0f, 2.0f};
    ecs::setComponent<Transform3DComp>(&scene, parent, parentT);

    // 先创建蓝灯（id 较小），再创建挂在父节点下的红灯
    Entity blue = makePointLight(&scene, {0.0f, 3.0f, 5.0f}, {0.0f, 0.5f, 1.0f});
    Entity red = ecs::createEntity(&scene);
    Transform3DComp childT{};
    childT.transform.position = {1.0f, 2.0f, 0.0f}; // 局部 (1,2,0)，父平移 (10,0,0) 缩放 2 -> 世界 (12,4,0)
    childT.parent = parent;
    ecs::setComponent<Transform3DComp>(&scene, red, childT);
    PointLightComp redLight{};
    redLight.color = {1.0f, 0.0f, 0.0f};
    redLight.intensity = 4.0f;
    redLight.range = 15.0f;
    ecs::setComponent<PointLightComp>(&scene, red, redLight);

    // 关闭蓝灯：Enabled{false} 不参与收集
    ecs::setComponent<ecs::Enabled>(&scene, blue, ecs::Enabled{false});
    const auto onlyRed = collectSceneLightsUniform(&scene);
    CHECK_NEAR(onlyRed.cameraPosCount.w, 1.0f, 1e-5f);
    CHECK_NEAR(onlyRed.lights[0].positionRange.x, 12.0f, 1e-4f);
    CHECK_NEAR(onlyRed.lights[0].positionRange.y, 4.0f, 1e-4f);
    CHECK_NEAR(onlyRed.lights[0].positionRange.w, 15.0f, 1e-4f);
    CHECK_NEAR(onlyRed.lights[0].colorIntensity.r, 1.0f, 1e-5f);
    CHECK_NEAR(onlyRed.lights[0].colorIntensity.w, 4.0f, 1e-5f);

    // 重新启用蓝灯后，按实体 id 升序蓝灯排在红灯之前
    ecs::setComponent<ecs::Enabled>(&scene, blue, ecs::Enabled{true});
    const auto both = collectSceneLightsUniform(&scene);
    CHECK_NEAR(both.cameraPosCount.w, 2.0f, 1e-5f);
    CHECK_NEAR(both.lights[0].colorIntensity.b, 1.0f, 1e-5f);
    CHECK_NEAR(both.lights[1].colorIntensity.r, 1.0f, 1e-5f);
}

TEST_CASE("graphics/SceneLights validates light configurations explicitly") {
    {
        ecs::Scene scene;
        Entity e = makePointLight(&scene, {0, 1, 0}, {1, 1, 1}, 0.0f); // range=0 非法
        (void)e;
        CHECK_THROWS_AS(collectSceneLightsUniform(&scene), std::invalid_argument);
    }
    {
        ecs::Scene scene;
        Entity e = ecs::createEntity(&scene); // 无 Transform3DComp 的点光源无法定位
        ecs::setComponent<PointLightComp>(&scene, e, PointLightComp{});
        CHECK_THROWS_AS(collectSceneLightsUniform(&scene), std::runtime_error);
    }
    {
        ecs::Scene scene;
        Entity e = ecs::createEntity(&scene);
        DirectionalLightComp d{};
        d.direction = {0.0f, 0.0f, 0.0f}; // 零方向非法
        ecs::setComponent<DirectionalLightComp>(&scene, e, d);
        CHECK_THROWS_AS(collectSceneLightsUniform(&scene), std::invalid_argument);
    }
    {
        ecs::Scene scene;
        Entity e = ecs::createEntity(&scene);
        DirectionalLightComp d{};
        d.intensity = -1.0f;
        ecs::setComponent<DirectionalLightComp>(&scene, e, d);
        CHECK_THROWS_AS(collectSceneLightsUniform(&scene), std::invalid_argument);
    }
    {
        ecs::Scene scene; // 同实体挂两种灯组件报错
        Entity e = makePointLight(&scene, {0, 1, 0}, {1, 1, 1});
        ecs::setComponent<DirectionalLightComp>(&scene, e, DirectionalLightComp{});
        CHECK_THROWS_AS(collectSceneLightsUniform(&scene), std::invalid_argument);
    }
    {
        ecs::Scene scene; // 超过 16 盏灯报错而非静默丢弃
        for (int i = 0; i < 17; ++i) makePointLight(&scene, {0, 1, 0}, {1, 1, 1});
        CHECK_THROWS_AS(collectSceneLightsUniform(&scene), std::runtime_error);
    }
}

TEST_CASE("graphics/SceneLights spot light computes cos cones and rejects invalid cone angles") {
    ecs::Scene scene;
    Entity e = ecs::createEntity(&scene);
    ecs::setComponent<Transform3DComp>(&scene, e, Transform3DComp{{{1, 5, 2}, {0, 0, 0}, {1, 1, 1}}});
    SpotLightComp s{};
    s.direction = {0.0f, -2.0f, 0.0f};
    s.innerConeDegrees = 0.0f;
    s.outerConeDegrees = 60.0f;
    ecs::setComponent<SpotLightComp>(&scene, e, s);

    const auto u = collectSceneLightsUniform(&scene);
    CHECK_NEAR(u.cameraPosCount.w, 1.0f, 1e-5f);
    CHECK_NEAR(u.lights[0].directionType.w, 2.0f, 1e-5f);
    CHECK_NEAR(u.lights[0].directionType.y, -1.0f, 1e-5f); // 方向已归一化
    CHECK_NEAR(u.lights[0].spotCos.x, 1.0f, 1e-4f);         // cos(0°)
    CHECK_NEAR(u.lights[0].spotCos.y, 0.5f, 1e-4f);         // cos(60°)

    s.outerConeDegrees = 200.0f; // 超出 180 非法
    ecs::setComponent<SpotLightComp>(&scene, e, s);
    CHECK_THROWS_AS(collectSceneLightsUniform(&scene), std::invalid_argument);

    s.innerConeDegrees = 20.0f;
    s.outerConeDegrees = 10.0f; // outer < inner 非法
    ecs::setComponent<SpotLightComp>(&scene, e, s);
    CHECK_THROWS_AS(collectSceneLightsUniform(&scene), std::invalid_argument);
}
