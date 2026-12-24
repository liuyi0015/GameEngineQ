#include "TestFramework.h"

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
