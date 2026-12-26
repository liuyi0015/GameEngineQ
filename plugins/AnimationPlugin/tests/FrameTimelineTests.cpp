#include "TestFramework.h"

#include <memory>
#include <vector>

#include <SDL3_image/SDL_image.h>

#include "AnimationSystem.h"
#include "FrameTimeline.h"
#include "core/ResourceManager.hpp"
#include "ecs/BaseComponents.h"
#include "ecs/Util.h"

namespace {
    struct SurfaceHolder {
        SDL_Surface* surface = nullptr;
    };

    struct FakeAnimGuard {
        IMG_Animation* anim = nullptr;
        SDL_Surface* f0 = nullptr;
        SDL_Surface* f1 = nullptr;
        std::string key;

        explicit FakeAnimGuard(std::string cacheKey) : key(std::move(cacheKey)) {
            f0 = SDL_CreateSurface(4, 4, SDL_PIXELFORMAT_RGBA32);
            f1 = SDL_CreateSurface(4, 4, SDL_PIXELFORMAT_RGBA32);
            anim = static_cast<IMG_Animation*>(SDL_malloc(sizeof(IMG_Animation)));
            anim->w = 4; anim->h = 4; anim->count = 2;
            anim->frames = static_cast<SDL_Surface**>(SDL_malloc(sizeof(SDL_Surface*) * 2));
            anim->delays = static_cast<int*>(SDL_malloc(sizeof(int) * 2));
            anim->frames[0] = f0; anim->delays[0] = 100; // 第0帧 [0, 0.1s)
            anim->frames[1] = f1; anim->delays[1] = 200; // 第1帧 [0.1, 0.3s)，总时长 0.3s
            ResourceManager::getInstance().getCache<IMG_Animation*>().set(key, anim);
        }
        ~FakeAnimGuard() {
            ResourceManager::getInstance().getCache<IMG_Animation*>().erase(key);
            IMG_FreeAnimation(anim); // 内部会销毁 f0/f1 并 SDL_free 数组
        }
    };

    class CountingTimeline final : public Timeline {
    public:
        int calls = 0;
        void updateValue(double, double) override { ++calls; }
    };
}

TEST_CASE("animation/FrameTimeline picks current frame interval and never writes dangling component address") {
    FakeAnimGuard guard("test-gif-safe-resolver");
    ecs::Scene scene;
    const Entity e = ecs::createEntity(&scene);
    ecs::setComponent(&scene, e, SurfaceHolder{nullptr});

    // resolver 每次写帧前现查组件地址，不提前缓存组件字段地址
    FrameTimeline::TargetResolver resolver = [&scene, e]() -> SDL_Surface** {
        auto* holder = ecs::getComponentPtr<SurfaceHolder>(&scene, e);
        return holder != nullptr ? &holder->surface : nullptr;
    };
    FrameTimeline timeline("test-gif-safe-resolver", resolver);

    CHECK_NEAR(timeline.naturalDuration(), 0.3, 1e-12);
    CHECK_NEAR(timeline.durationSeconds(), 0.3, 1e-12);

    // 区间选择：0.05 处于第 0 帧 [0,0.1) 内，不提前跳到第 1 帧
    timeline.updateValue(0.05, 0.3);
    CHECK_TRUE(ecs::getComponentPtr<SurfaceHolder>(&scene, e)->surface == guard.f0);
    timeline.updateValue(0.15, 0.3);
    CHECK_TRUE(ecs::getComponentPtr<SurfaceHolder>(&scene, e)->surface == guard.f1);
    timeline.updateValue(0.29, 0.3); // 末帧保持到 duration 结束不越界
    CHECK_TRUE(ecs::getComponentPtr<SurfaceHolder>(&scene, e)->surface == guard.f1);

    // 旧组件被整体 setComponent 替换（内存位置可能改变）后，下一次写入必须命中新组件
    ecs::setComponent(&scene, e, SurfaceHolder{nullptr});
    timeline.updateValue(0.05, 0.3);
    CHECK_TRUE(ecs::getComponentPtr<SurfaceHolder>(&scene, e)->surface == guard.f0);

    // 组件移除与实体销毁后，更新安全跳过不崩不写野内存
    ecs::removeComponent<SurfaceHolder>(&scene, e);
    timeline.updateValue(0.15, 0.3);
    ecs::destroyEntity(&scene, e);
    timeline.updateValue(0.15, 0.3);
}

TEST_CASE("animation/FrameTimeline handles missing cache key without crashing") {
    ecs::Scene scene;
    const Entity e = ecs::createEntity(&scene);
    ecs::setComponent(&scene, e, SurfaceHolder{nullptr});
    FrameTimeline missing("key-not-in-cache-xyz", [&]() -> SDL_Surface** {
        auto* h = ecs::getComponentPtr<SurfaceHolder>(&scene, e);
        return h ? &h->surface : nullptr;
    });
    missing.updateValue(0.5, 1.0);
    CHECK_TRUE(ecs::getComponentPtr<SurfaceHolder>(&scene, e)->surface == nullptr);
}

TEST_CASE("animation/AnimationSystem drives only currentIndex clip and respects playing and bounds") {
    ecs::Scene scene;
    const Entity e = ecs::createEntity(&scene);
    ecs::setComponent(&scene, e, ecs::Enabled{true});

    auto t0 = std::make_shared<CountingTimeline>();
    auto t1 = std::make_shared<CountingTimeline>();
    AnimationFlag flag;
    AnimationClip c0; c0.duration = 10.0; c0.loop = false; c0.timelines.push_back(t0);
    AnimationClip c1; c1.duration = 10.0; c1.loop = false; c1.timelines.push_back(t1);
    flag.anims.push_back(c0);
    flag.anims.push_back(c1);
    flag.currentIndex = 1; // 显式指定播放第 2 个片段，不再写死 index=0
    flag.playing = true;
    ecs::setComponent(&scene, e, flag);

    AnimationSystem system;
    ecs::addSystem(&scene, &system, {});
    scene.init();

    scene.update(0.1);
    CHECK_EQ(t0->calls, 0);
    CHECK_EQ(t1->calls, 1);

    // playing=false 暂停推进
    ecs::getComponentPtr<AnimationFlag>(&scene, e)->playing = false;
    scene.update(0.1);
    CHECK_EQ(t1->calls, 1);

    // currentIndex 越界安全跳过
    ecs::getComponentPtr<AnimationFlag>(&scene, e)->playing = true;
    ecs::getComponentPtr<AnimationFlag>(&scene, e)->currentIndex = 99;
    scene.update(0.1);
    CHECK_EQ(t0->calls, 0);
    CHECK_EQ(t1->calls, 1);

    scene.end();
}
