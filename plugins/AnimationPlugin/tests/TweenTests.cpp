#include "TestFramework.h"

#include <array>

#include "Easing.h"
#include "TweenComponents.h"
#include "TweenSystem.h"
#include "ecs/BaseComponents.h"
#include "ecs/Util.h"
#include "ecs/comps/RenderComponents.h"
#include "ecs/util/TransformSceneUtil.h"

TEST_CASE("animation/easing new curves endpoints and bounce elastic") {
    CHECK_NEAR(anim::easeOutBounce(0.0f), 0.0f, 0.0001f);
    CHECK_NEAR(anim::easeOutBounce(1.0f), 1.0f, 0.0001f);
    CHECK_NEAR(anim::easeOutElastic(0.0f), 0.0f, 0.0001f);
    CHECK_NEAR(anim::easeOutElastic(1.0f), 1.0f, 0.0001f);
    CHECK_NEAR(anim::oscillateSine(0.25f), 1.0f, 0.0001f);
    CHECK_NEAR(anim::oscillateSine(0.5f), 0.0f, 0.0001f);
    CHECK_NEAR(anim::oscillateSine(0.75f), -1.0f, 0.0001f);
}

TEST_CASE("animation/tween interpolates Transform2D with explicit order and locks final value") {
    TweenSystem sys;   // System 先声明，Scene 后声明（栈析构顺序安全）
    ecs::Scene scene;
    sys.scene = &scene;

    Entity e = ecs::createEntity(&scene);
    ecs::setComponent<Transform2DComp>(&scene, e, Transform2DComp{});

    TweenTrack tr;
    tr.property = TweenProperty::PosY;
    tr.easing = TweenEasing::EaseOutQuad;
    tr.from = 0.0f;
    tr.to = 100.0f;
    tr.duration = 1.0f;
    ecs::setComponent<TweenComp>(&scene, e, TweenComp{{tr}, true});

    sys.update(0.5); // easeOutQuad(0.5)=0.75 -> 75
    CHECK_NEAR(ecs::getComponentPtr<Transform2DComp>(&scene, e)->transform.position.y, 75.0f, 0.01f);
    CHECK_FALSE(ecs::getComponentPtr<TweenComp>(&scene, e)->allFinished());

    sys.update(0.5); // 到终点
    CHECK_NEAR(ecs::getComponentPtr<Transform2DComp>(&scene, e)->transform.position.y, 100.0f, 0.01f);
    CHECK_TRUE(ecs::getComponentPtr<TweenComp>(&scene, e)->allFinished());

    // 完成后外部手动改属性不应被 TweenSystem 覆盖回去
    ecs::getComponentPtr<Transform2DComp>(&scene, e)->transform.position.y = 42.0f;
    sys.update(0.1);
    CHECK_NEAR(ecs::getComponentPtr<Transform2DComp>(&scene, e)->transform.position.y, 42.0f, 0.01f);
}

TEST_CASE("animation/tween loop, color alpha and disabled entity pause") {
    TweenSystem sys;
    ecs::Scene scene;
    sys.scene = &scene;

    Entity loopE = ecs::createEntity(&scene);
    ecs::setComponent<Transform2DComp>(&scene, loopE, Transform2DComp{});
    ecs::setComponent<ecs::Enabled>(&scene, loopE, ecs::Enabled{false}); // 禁用则不推进

    TweenTrack loopTr;
    loopTr.property = TweenProperty::PosX;
    loopTr.easing = TweenEasing::Linear;
    loopTr.from = 0.0f; loopTr.to = 10.0f; loopTr.duration = 1.0f; loopTr.loop = true;
    ecs::setComponent<TweenComp>(&scene, loopE, TweenComp{{loopTr}, true});

    sys.update(0.5);
    CHECK_NEAR(ecs::getComponentPtr<Transform2DComp>(&scene, loopE)->transform.position.x, 0.0f, 0.01f);

    ecs::getComponentPtr<ecs::Enabled>(&scene, loopE)->value = true;
    sys.update(2.25); // 超过一个周期，取模 elapsed=0.25 -> PosX=2.5，且循环轨道永不 finished
    CHECK_NEAR(ecs::getComponentPtr<Transform2DComp>(&scene, loopE)->transform.position.x, 2.5f, 0.01f);
    CHECK_FALSE(ecs::getComponentPtr<TweenComp>(&scene, loopE)->allFinished());

    // 2D alpha 补间：只改 frag_params 第 4 项，保留前 3 项 RGB
    Entity alphaE = ecs::createEntity(&scene);
    Drawable2DFlag d{};
    d.material.passRecipeMap["frag_params"] = std::array<float, 16>{0.2f, 0.3f, 0.4f, 1.0f, 0,0,0,0,0,0,0,0,0,0,0,0};
    ecs::setComponent<Drawable2DFlag>(&scene, alphaE, d);
    TweenTrack aTr;
    aTr.property = TweenProperty::ColorAlpha2D;
    aTr.easing = TweenEasing::Linear;
    aTr.from = 1.0f; aTr.to = 0.2f; aTr.duration = 0.5f;
    ecs::setComponent<TweenComp>(&scene, alphaE, TweenComp{{aTr}, true});

    sys.update(0.25); // linear(0.5) -> alpha = 0.6
    auto* dd = ecs::getComponentPtr<Drawable2DFlag>(&scene, alphaE);
    const auto& p = std::any_cast<const std::array<float, 16>&>(dd->material.passRecipeMap.at("frag_params"));
    CHECK_NEAR(p[0], 0.2f, 0.0001f);
    CHECK_NEAR(p[3], 0.6f, 0.0001f);
}
