#include "TestFramework.h"

#include "ecs/BaseComponents.h"
#include "ecs/Scene.h"
#include "ecs/System.h"
#include "ecs/Util.h"

#include <algorithm>
#include <string>
#include <vector>

namespace {
    struct Health {
        int value = 100;
    };

    class RecordingSystem final : public ecs::System {
    public:
        RecordingSystem(std::string name, std::vector<std::string>& log)
            : name(std::move(name)), log(log) {
        }

        void start() override { log.push_back(name + ".start"); }
        void end() override { log.push_back(name + ".end"); }
        void update(const double deltaTime) override {
            lastDeltaTime = deltaTime;
            log.push_back(name + ".update");
        }
        void fixed_update(double) override { log.push_back(name + ".fixed"); }
        void draw() override { log.push_back(name + ".draw"); }

        double lastDeltaTime = 0.0;

    private:
        std::string name;
        std::vector<std::string>& log;
    };
}

TEST_CASE("ecs/components can be attached queried and modified") {
    ecs::Scene scene;
    const auto entity = ecs::createEntity(&scene);
    ecs::setComponent(&scene, entity, Health{50});

    auto* health = ecs::getComponentPtr<Health>(&scene, entity);
    CHECK_TRUE(health != nullptr);
    CHECK_EQ(health->value, 50);

    health->value = 25;
    CHECK_EQ(ecs::getComponentPtr<Health>(&scene, entity)->value, 25);
    CHECK_EQ(ecs::getComponentPtr<Health>(&scene, entity + 1), nullptr);
    CHECK_EQ(ecs::getComponentPtr<int>(&scene, entity), nullptr);
}

TEST_CASE("ecs/entities have unique increasing ids") {
    ecs::Scene scene;
    CHECK_EQ(ecs::createEntity(&scene), 0u);
    CHECK_EQ(ecs::createEntity(&scene), 1u);
    CHECK_EQ(ecs::createEntity(&scene), 2u);
}

TEST_CASE("ecs/destroyed entity ids are recycled before new ids") {
    ecs::Scene scene;
    const auto first = ecs::createEntity(&scene);
    const auto recycled = ecs::createEntity(&scene);
    const auto last = ecs::createEntity(&scene);
    ecs::setComponent(&scene, recycled, Health{70});
    ecs::setComponent(&scene, last, Health{90});

    CHECK_TRUE(ecs::destroyEntity(&scene, recycled));
    CHECK_EQ(ecs::createEntity(&scene), recycled);
    CHECK_EQ(scene.aliveEntities.size(), 3u);
    CHECK_EQ(ecs::getComponentPtr<Health>(&scene, recycled), nullptr);
    CHECK_EQ(ecs::getComponentPtr<Health>(&scene, last)->value, 90);

    const auto next = ecs::createEntity(&scene);
    CHECK_EQ(next, 3u);
    CHECK_TRUE(next != first && next != recycled && next != last);
}

TEST_CASE("ecs/sparse set swap remove keeps remaining component lookups correct") {
    ecs::Scene scene;
    const auto first = ecs::createEntity(&scene);
    const auto middle = ecs::createEntity(&scene);
    const auto last = ecs::createEntity(&scene);
    ecs::setComponent(&scene, first, Health{10});
    ecs::setComponent(&scene, middle, Health{20});
    ecs::setComponent(&scene, last, Health{30});

    CHECK_TRUE(ecs::removeComponent<Health>(&scene, first));
    CHECK_EQ(ecs::getComponentPtr<Health>(&scene, first), nullptr);
    CHECK_EQ(ecs::getComponentPtr<Health>(&scene, middle)->value, 20);
    CHECK_EQ(ecs::getComponentPtr<Health>(&scene, last)->value, 30);
    CHECK_EQ(ecs::getEntities<Health>(&scene).size(), 2u);
}

TEST_CASE("ecs/reviving a recycled id with setComponent cannot duplicate the id") {
    ecs::Scene scene;
    const auto entity = ecs::createEntity(&scene);
    CHECK_TRUE(ecs::destroyEntity(&scene, entity));
    ecs::setComponent(&scene, entity, Health{40});
    CHECK_TRUE(ecs::isEntityAlive(&scene, entity));
    CHECK_EQ(ecs::createEntity(&scene), 1u);
    CHECK_EQ(scene.aliveEntities.size(), 2u);
}

TEST_CASE("ecs/component queries return each matching entity once") {
    ecs::Scene scene;
    const auto first = ecs::createEntity(&scene);
    const auto second = ecs::createEntity(&scene);
    const auto third = ecs::createEntity(&scene);
    ecs::setComponent(&scene, first, Health{10});
    ecs::setComponent(&scene, second, Health{20});
    ecs::setComponent(&scene, second, std::string("also present"));

    const auto matches = ecs::getEntities<Health>(&scene);
    CHECK_EQ(matches.size(), 2u);
    CHECK_TRUE(std::find(matches.begin(), matches.end(), first) != matches.end());
    CHECK_TRUE(std::find(matches.begin(), matches.end(), second) != matches.end());
    CHECK_TRUE(std::find(matches.begin(), matches.end(), third) == matches.end());
}

TEST_CASE("ecs/systems execute in ascending priority order") {
    std::vector<std::string> log;
    RecordingSystem early("early", log);
    RecordingSystem late("late", log);

    {
        ecs::Scene scene;
        ecs::ExecutionOrders lateOrders;
        lateOrders.start_order = 10;
        lateOrders.end_order = 10;
        lateOrders.update_order = 10;
        lateOrders.fixed_update_order = 10;
        lateOrders.draw_order = 10;
        const auto lateId = ecs::addSystem(&scene, &late, lateOrders);

        ecs::ExecutionOrders earlyOrders;
        earlyOrders.start_order = -10;
        earlyOrders.end_order = -10;
        earlyOrders.update_order = -10;
        earlyOrders.fixed_update_order = -10;
        earlyOrders.draw_order = -10;
        const auto earlyId = ecs::addSystem(&scene, &early, earlyOrders);

        CHECK_EQ(ecs::getSystemById(&scene, earlyId), &early);
        CHECK_EQ(ecs::getSystemById(&scene, lateId), &late);
        scene.init();
        scene.update(0.25);
        scene.fixed_update(0.02);
        scene.draw();
        CHECK_NEAR(early.lastDeltaTime, 0.25, 1e-12);
        CHECK_NEAR(late.lastDeltaTime, 0.25, 1e-12);
    }

    const std::vector<std::string> expected = {
        "early.start", "late.start",
        "early.update", "late.update",
        "early.fixed", "late.fixed",
        "early.draw", "late.draw",
        "early.end", "late.end"
    };
    CHECK_TRUE(log == expected);
}


namespace {
    struct DestroyTargetTag {};

    class PriorityDestroySystem final : public ecs::System {
    public:
        explicit PriorityDestroySystem(Entity target) : target(target) {}
        void fixed_update(double) override { ecs::destroyEntity(scene, target); }
    private:
        Entity target;
    };

    class ObserveBoardSystem final : public ecs::System {
    public:
        explicit ObserveBoardSystem(Entity observed, bool& sawAliveAfterEarlierSystem)
            : observed(observed), sawAliveAfterEarlierSystem(sawAliveAfterEarlierSystem) {}
        void fixed_update(double) override {
            sawAliveAfterEarlierSystem = ecs::isEntityAlive(scene, observed) ||
                                         ecs::getComponentPtr<Health>(scene, observed) != nullptr;
        }
    private:
        Entity observed;
        bool& sawAliveAfterEarlierSystem;
    };

    class SelfDestructNeighbourSystem final : public ecs::System {
    public:
        explicit SelfDestructNeighbourSystem(Entity victim) : victim(victim) {}
        int updateCount = 0;
        void update(double) override {
            auto entities = ecs::getEntities<DestroyTargetTag>(scene);
            std::sort(entities.begin(), entities.end()); // 固定遍历顺序，消除 map 顺序影响
            for (Entity e : entities) {
                if (ecs::getComponentPtr<ecs::Enabled>(scene, e) == nullptr) {
                    continue; // 立即销毁后，同循环内尚未处理的实体直接查不到组件
                }
                ++updateCount;
                ecs::destroyEntity(scene, victim);
            }
        }
    private:
        Entity victim;
    };
}

TEST_CASE("ecs/destroyEntity removes entity immediately and is idempotent") {
    ecs::Scene scene;
    const Entity a = ecs::createEntity(&scene);
    const Entity b = ecs::createEntity(&scene);
    ecs::setComponent(&scene, a, ecs::Enabled{true});
    ecs::setComponent(&scene, a, Health{50});
    ecs::setComponent(&scene, b, ecs::Enabled{true});
    ecs::setComponent(&scene, b, Health{80});

    CHECK_TRUE(ecs::isEntityAlive(&scene, a));
    CHECK_TRUE(ecs::destroyEntity(&scene, a));
    CHECK_FALSE(ecs::isEntityAlive(&scene, a));
    CHECK_EQ(ecs::getComponentPtr<Health>(&scene, a), nullptr);
    CHECK_EQ(ecs::getComponentPtr<ecs::Enabled>(&scene, a), nullptr);
    CHECK_TRUE(ecs::getEntities<Health>(&scene).size() == 1u);
    CHECK_TRUE(ecs::getEntities(&scene).size() == 1u);

    // 重复销毁和不存在 id 均安全返回 false
    CHECK_FALSE(ecs::destroyEntity(&scene, a));
    CHECK_FALSE(ecs::destroyEntity(&scene, 999999));
    CHECK_EQ(ecs::getComponentPtr<Health>(&scene, b)->value, 80);
}

TEST_CASE("ecs/removeComponent removes only target component") {
    ecs::Scene scene;
    const Entity e = ecs::createEntity(&scene);
    ecs::setComponent(&scene, e, Health{10});
    ecs::setComponent(&scene, e, std::string("label"));

    CHECK_TRUE(ecs::removeComponent<Health>(&scene, e));
    CHECK_FALSE(ecs::removeComponent<Health>(&scene, e));
    CHECK_EQ(ecs::getComponentPtr<Health>(&scene, e), nullptr);
    CHECK_TRUE(ecs::getComponentPtr<std::string>(&scene, e) != nullptr);
    CHECK_TRUE(ecs::isEntityAlive(&scene, e));
    CHECK_TRUE(ecs::getEntities(&scene).size() == 1u);
    // 实体没有任何组件时仍视为存活，直到 destroyEntity
    CHECK_TRUE(ecs::removeComponent<std::string>(&scene, e));
    CHECK_TRUE(ecs::isEntityAlive(&scene, e));
}

TEST_CASE("ecs/system priority decides immediate destroy versus game over order") {
    // 销毁系统 order=-10 先于观察/判负系统 order=+10：观察方必须立刻看到已销毁状态
    ecs::Scene scene;
    const Entity rowBlock = ecs::createEntity(&scene);
    ecs::setComponent(&scene, rowBlock, Health{1});
    bool sawAlive = true;
    PriorityDestroySystem destroyer(rowBlock);
    ObserveBoardSystem observer(rowBlock, sawAlive);
    ecs::ExecutionOrders early; early.fixed_update_order = -10;
    ecs::ExecutionOrders late; late.fixed_update_order = 10;
    ecs::addSystem(&scene, &observer, late);
    ecs::addSystem(&scene, &destroyer, early);
    scene.init();
    scene.fixed_update(0.016);
    CHECK_FALSE(sawAlive);
    scene.end();
    ecs::destroyEntity(&scene, rowBlock);
}

TEST_CASE("ecs/immediate destroy inside MonoBehaviour loop skips destroyed pending entity") {
    ecs::Scene scene;
    const Entity first = ecs::createEntity(&scene);
    const Entity second = ecs::createEntity(&scene);
    for (Entity e : {first, second}) {
        ecs::setComponent(&scene, e, ecs::Enabled{true});
        ecs::setComponent(&scene, e, DestroyTargetTag{});
    }
    // 快照按 id 排序后 first(0) 先执行并立即销毁 second(1)，second 在循环内被跳过
    SelfDestructNeighbourSystem sys(second);
    ecs::addSystem(&scene, &sys, {});
    scene.init();
    scene.update(0.016);
    // first 执行时立即销毁了 second；second 轮到快照循环时因 Enabled 已不存在被跳过
    CHECK_EQ(sys.updateCount, 1);
    CHECK_FALSE(ecs::isEntityAlive(&scene, second));
    CHECK_TRUE(ecs::isEntityAlive(&scene, first));
}
