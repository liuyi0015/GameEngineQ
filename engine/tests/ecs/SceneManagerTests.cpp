#include "TestFramework.h"

#include <string>
#include <vector>

#include "ecs/SceneManager.h"
#include "ecs/Util.h"

namespace {
    struct ManagerTag {};

    class ProbeSystem final : public ecs::System {
    public:
        ProbeSystem(std::string label, std::vector<std::string>& log)
            : label(std::move(label)), log(log) {
        }

        void start() override {
            log.push_back(label + ".start");
            lastSceneInStart = scene;
        }
        void end() override { log.push_back(label + ".end"); }
        void fixed_update(double) override { log.push_back(label + ".fixed"); }
        void update(double) override {
            log.push_back(label + ".update");
            lastSceneInUpdate = scene;
        }
        void draw() override { log.push_back(label + ".draw"); }

        std::string label;
        std::vector<std::string>& log;
        ecs::Scene* lastSceneInStart = nullptr;
        ecs::Scene* lastSceneInUpdate = nullptr;
    };

    bool before(const std::vector<std::string>& log, const std::string& a, const std::string& b) {
        for (const auto& item : log) {
            if (item == a) return true;
            if (item == b) return false;
        }
        return false;
    }
}

TEST_CASE("ecs/SceneManager switches scenes in end-then-start order and drives only current scene") {
    std::vector<std::string> log;
    // 先声明 System 后声明 Scene，保证作用域结束时 Scene 先析构（其析构内部 end 时 System 仍存活）。
    ProbeSystem s1("s1", log);
    ProbeSystem s2("s2", log);
    ecs::SceneManager mgr; // mgr 最后声明最先析构，且不触碰 Scene

    ecs::Scene scene1;
    ecs::Scene scene2;
    ecs::addSystem(&scene1, &s1, {});
    ecs::addSystem(&scene2, &s2, {});

    // 未切场景前驱动循环是安全的空操作
    mgr.fixed_update(0.016);
    mgr.update(0.016);
    mgr.draw();
    CHECK_TRUE(mgr.current() == nullptr);

    CHECK_TRUE(mgr.registerScene("scene1", &scene1));
    CHECK_TRUE(mgr.registerScene("scene2", &scene2));
    CHECK_FALSE(mgr.registerScene("scene1", &scene2)); // 重名拒绝
    CHECK_FALSE(mgr.registerScene("empty", nullptr));

    CHECK_TRUE(mgr.switchTo("scene1"));
    CHECK_EQ(mgr.currentName(), std::string("scene1"));
    mgr.update(0.016);
    mgr.draw();

    log.clear();
    CHECK_TRUE(mgr.switchTo("scene2"));
    CHECK_EQ(mgr.currentName(), std::string("scene2"));
    mgr.fixed_update(0.016);
    mgr.update(0.016);
    mgr.draw();

    // 严格顺序：s1.end 早于 s2.start
    CHECK_TRUE(before(log, "s1.end", "s2.start"));
    // 非当前场景 s1 不再收到 fixed/update/draw；当前场景 s2 收到
    bool sawS1Update = false, sawS2Update = false, sawS2Fixed = false, sawS2Draw = false;
    for (const auto& e : log) {
        if (e == "s1.update" || e == "s1.fixed" || e == "s1.draw") sawS1Update = true;
        if (e == "s2.update") sawS2Update = true;
        if (e == "s2.fixed") sawS2Fixed = true;
        if (e == "s2.draw") sawS2Draw = true;
    }
    CHECK_FALSE(sawS1Update);
    CHECK_TRUE(sawS2Update && sawS2Fixed && sawS2Draw);
}

TEST_CASE("ecs/SceneManager failed or duplicate switch is non-destructive") {
    std::vector<std::string> log;
    ProbeSystem s1("s1", log);
    ecs::Scene scene1;
    ecs::addSystem(&scene1, &s1, {});

    ecs::SceneManager mgr;
    CHECK_FALSE(mgr.switchTo("missing")); // 未注册时不报错崩溃
    CHECK_TRUE(mgr.registerScene("scene1", &scene1));
    CHECK_TRUE(mgr.switchTo("scene1"));

    log.clear();
    CHECK_FALSE(mgr.switchTo("missing"));
    CHECK_EQ(mgr.currentName(), std::string("scene1"));
    CHECK_TRUE(log.empty()); // 失败的切换不影响当前场景，也不触发 end

    CHECK_TRUE(mgr.switchTo("scene1"));
    CHECK_TRUE(log.empty()); // 重复切到同一场景幂等，不重复 end/start
}

TEST_CASE("ecs/SceneManager rebinds shared System scene pointer across scenes") {
    std::vector<std::string> log;
    ProbeSystem shared("shared", log);
    ecs::Scene scene1;
    ecs::Scene scene2;
    // 两个场景共享同一个 System 实例：后注册的 scene2 会让 shared.scene 暂时指向 scene2
    ecs::addSystem(&scene1, &shared, {});
    ecs::addSystem(&scene2, &shared, {});

    ecs::SceneManager mgr;
    mgr.registerScene("scene1", &scene1);
    mgr.registerScene("scene2", &scene2);

    mgr.switchTo("scene1");
    CHECK_TRUE(shared.lastSceneInStart == &scene1);
    mgr.update(0.016);
    CHECK_TRUE(shared.lastSceneInUpdate == &scene1);

    mgr.switchTo("scene2");
    CHECK_TRUE(shared.lastSceneInStart == &scene2);
    mgr.update(0.016);
    CHECK_TRUE(shared.lastSceneInUpdate == &scene2);

    mgr.switchTo("scene1");
    CHECK_TRUE(shared.lastSceneInStart == &scene1);
    mgr.update(0.016);
    CHECK_TRUE(shared.lastSceneInUpdate == &scene1);
}

TEST_CASE("ecs/SceneManager unregister current scene ends and clears it") {
    std::vector<std::string> log;
    ProbeSystem s1("s1", log);
    ecs::Scene scene1;
    ecs::addSystem(&scene1, &s1, {});

    ecs::SceneManager mgr;
    mgr.registerScene("scene1", &scene1);
    mgr.switchTo("scene1");
    log.clear();

    CHECK_TRUE(mgr.unregisterScene("scene1"));
    CHECK_TRUE(mgr.current() == nullptr);
    CHECK_TRUE(log == std::vector<std::string>{"s1.end"});
    CHECK_FALSE(mgr.unregisterScene("scene1"));
}
