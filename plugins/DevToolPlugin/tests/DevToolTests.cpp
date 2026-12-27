#include "TestFramework.h"

#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

#include "DevTool.h"
#include "core/Json.h"
#include "ecs/BaseComponents.h"
#include "ecs/Util.h"
#include "ecs/util/TransformSceneUtil.h"

TEST_CASE("devtool/collectNearbyNamedEntities filters radius, sorts by distance and respects maxCount") {
    ecs::Scene scene;
    auto spawnNamed = [&](const std::string& name, float x, float y, float z) {
        Entity e = ecs::createEntity(&scene);
        ecs::setComponent<ecs::Name>(&scene, e, ecs::Name{name});
        ecs::setComponent<Transform3DComp>(&scene, e, Transform3DComp{{{x, y, z}, {0, 0, 0}, {1, 1, 1}}});
        return e;
    };
    const Entity farE = spawnNamed("prefab:far", 50.0f, 0.0f, 0.0f);
    const Entity midE = spawnNamed("prefab:mid", 3.0f, 0.0f, 0.0f);
    const Entity nearE = spawnNamed("prefab:near", 1.0f, 0.0f, 1.0f);
    Entity unnamed = ecs::createEntity(&scene);
    ecs::setComponent<Transform3DComp>(&scene, unnamed, Transform3DComp{{{0.5f, 0.0f, 0.0f}, {0, 0, 0}, {1, 1, 1}}});

    // 子实体世界坐标换算验证：父在 (10,0,0)，子本地 (2,0,0) -> 世界 x=12，距原点 12 超出 radius 4 不入选
    Entity parent = spawnNamed("parentRoot", 10.0f, 0.0f, 0.0f);
    Entity child = ecs::createEntity(&scene);
    ecs::setComponent<ecs::Name>(&scene, child, ecs::Name{"childNamed"});
    ecs::setComponent<Transform3DComp>(&scene, child, Transform3DComp{{{2.0f, 0.0f, 0.0f}, {0, 0, 0}, {1, 1, 1}}, parent});

    const auto res = devtool::collectNearbyNamedEntities(&scene, {0.0f, 0.0f, 0.0f}, 4.0f, 8);
    CHECK_EQ(res.size(), static_cast<size_t>(2));
    CHECK_EQ(res[0].entity, nearE);
    CHECK_EQ(res[1].entity, midE);
    (void)farE;
    (void)child;

    const auto top1 = devtool::collectNearbyNamedEntities(&scene, {0.0f, 0.0f, 0.0f}, 4.0f, 1);
    CHECK_EQ(top1.size(), static_cast<size_t>(1));
    CHECK_TRUE(top1[0].name == "prefab:near");
}

TEST_CASE("devtool/triggerHotReload handles success, explicit failure and thrown exception without crashing") {
    devtool::DevTool tool;
    std::vector<std::string> notices;
    tool.setNoticeHandler([&](const std::string& s) { notices.push_back(s); });

    int callCount = 0;
    tool.setHotReloadHandler([&](std::string& msg) {
        ++callCount;
        if (callCount == 1) { msg = "重载成功 12 实例"; return true; }
        if (callCount == 2) { msg = "门洞被挡"; return false; }
        throw std::runtime_error("非法 JSON 第 3 行");
    });

    CHECK_TRUE(tool.triggerHotReload());
    CHECK_FALSE(tool.triggerHotReload());
    CHECK_FALSE(tool.triggerHotReload()); // 抛异常被捕获，进程不崩
    CHECK_EQ(callCount, 3);
    CHECK_EQ(notices.size(), static_cast<size_t>(3));
    CHECK_TRUE(notices[1].find("门洞被挡") != std::string::npos);
    CHECK_TRUE(notices[2].find("非法 JSON 第 3 行") != std::string::npos);
}

TEST_CASE("devtool/triggerFeedback writes readable txt and single-line jsonl with continuing sequence") {
    const std::string dir = "devtool_test_feedback_tmp";
    std::filesystem::remove_all(dir);

    devtool::Config cfg;
    cfg.outputDir = dir;
    cfg.captureScreenshot = false; // 单测无窗口，纯文本与 JSON 落盘
    cfg.nearbyRadius = 5.0f;

    ecs::Scene scene;
    Entity e1 = ecs::createEntity(&scene);
    ecs::setComponent<ecs::Name>(&scene, e1, ecs::Name{"prefab:chair_wood#42"});
    ecs::setComponent<Transform3DComp>(&scene, e1, Transform3DComp{{{1.2f, 0.0f, 0.0f}, {0, 0, 0}, {1, 1, 1}}});

    devtool::DevTool tool1;
    tool1.configure(cfg);
    tool1.setFeedbackContextProvider([] {
        devtool::FeedbackContext c;
        c.position = {0.0f, 0.0f, 0.0f};
        c.yawDeg = 90.0f;
        c.areaTitle = "薄荷楼 · 测试房";
        c.interactHint = "[E] 坐下";
        c.note = "步行模式";
        return c;
    });

    std::string summary1, img1;
    CHECK_TRUE(tool1.triggerFeedback(nullptr, &scene, summary1, img1));
    std::string summary2, img2;
    CHECK_TRUE(tool1.triggerFeedback(nullptr, &scene, summary2, img2));

    // 新实例模拟重启进程，编号应从已有行数续上（第 3 条而不是第 1 条）
    devtool::DevTool tool2;
    tool2.configure(cfg);
    tool2.setFeedbackContextProvider([] { return devtool::FeedbackContext{}; });
    std::string summary3, img3;
    CHECK_TRUE(tool2.triggerFeedback(nullptr, &scene, summary3, img3));
    CHECK_TRUE(summary3.find("#0003") != std::string::npos);

    std::ifstream inTxt(dir + "/feedback.txt", std::ios::binary);
    std::string txtAll((std::istreambuf_iterator<char>(inTxt)), std::istreambuf_iterator<char>());
    CHECK_TRUE(txtAll.find("prefab:chair_wood#42") != std::string::npos);
    CHECK_TRUE(txtAll.find("薄荷楼 · 测试房") != std::string::npos);
    CHECK_TRUE(txtAll.find("#0003") != std::string::npos);

    std::ifstream inJson(dir + "/feedback.jsonl", std::ios::binary);
    std::string line;
    int lineCount = 0;
    while (std::getline(inJson, line)) {
        if (line.empty()) continue;
        ++lineCount;
        gamejson::Value parsed;
        std::string err;
        CHECK_TRUE(gamejson::Value::parse(line, parsed, &err));
        CHECK_TRUE(parsed.contains("seq"));
        CHECK_EQ(parsed.get("seq").asInt(0), lineCount);
        CHECK_TRUE(parsed.get("nearby").isArray());
        CHECK_EQ(parsed.get("nearby").arr.size(), static_cast<size_t>(1));
    }
    CHECK_EQ(lineCount, 3);
    inTxt.close();
    inJson.close();
    std::filesystem::remove_all(dir);
}


TEST_CASE("devtool/remark bar handles UTF-8 text input, backspace of Chinese char, Enter and Esc save semantics, and cleans overlay entities") {
    const std::string dir = "devtool_remark_tmp";
    std::filesystem::remove_all(dir);

    ecs::Scene scene;
    Entity baseE = ecs::createEntity(&scene);
    ecs::setComponent<ecs::Name>(&scene, baseE, ecs::Name{"prefab:sofa#1"});
    ecs::setComponent<Transform3DComp>(&scene, baseE, Transform3DComp{{{1, 0, 0}, {0, 0, 0}, {1, 1, 1}}});

    devtool::Config cfg;
    cfg.outputDir = dir;
    cfg.captureScreenshot = false;
    cfg.promptRemarkOnF8 = true;

    {
        auto tool = std::make_unique<devtool::DevTool>();
        tool->configure(cfg);
        tool->setFeedbackContextProvider([] {
            devtool::FeedbackContext c;
            c.areaTitle = "薄荷楼 · 客厅";
            return c;
        });

        // 第一次：TEXT_INPUT 输入 "abc沙发" -> 退格删掉 "发" -> 按 Enter 保存
        tool->startFeedbackCapture(nullptr, &scene);
        CHECK_TRUE(tool->isCapturingText());
        tool->update(nullptr, &scene);
        CHECK_TRUE(tool->blocksGameInput());

        SDL_Event evIn{};
        evIn.type = SDL_EVENT_TEXT_INPUT;
        evIn.text.text = "abc沙发";
        CHECK_TRUE(tool->handleEvent(evIn));

        SDL_Event evBk{};
        evBk.type = SDL_EVENT_KEY_DOWN;
        evBk.key.scancode = SDL_SCANCODE_BACKSPACE;
        evBk.key.repeat = false;
        CHECK_TRUE(tool->handleEvent(evBk));

        SDL_Event evEnter{};
        evEnter.type = SDL_EVENT_KEY_DOWN;
        evEnter.key.scancode = SDL_SCANCODE_RETURN;
        evEnter.key.repeat = false;
        CHECK_TRUE(tool->handleEvent(evEnter));
        CHECK_FALSE(tool->isCapturingText());

        // 紧接着下一帧 update，Esc 的 isPressed 仍被 blocksGameInput 屏蔽
        tool->update(nullptr, &scene);
        CHECK_TRUE(tool->blocksGameInput());

        // 第二次：再按 F8 开始（输入期间再按 F8 不重复开新条），按 Esc 直接存无备注本条
        tool->startFeedbackCapture(nullptr, &scene);
        tool->startFeedbackCapture(nullptr, &scene); // 重复 F8 忽略
        SDL_Event evEsc{};
        evEsc.type = SDL_EVENT_KEY_DOWN;
        evEsc.key.scancode = SDL_SCANCODE_ESCAPE;
        evEsc.key.repeat = false;
        CHECK_TRUE(tool->handleEvent(evEsc));
        CHECK_FALSE(tool->isCapturingText());

        // 第三次：停在正在输入状态直接析构插件，验证弹窗实体不泄漏、不留在场景里
        tool->startFeedbackCapture(nullptr, &scene);
        CHECK_TRUE(tool->isCapturingText());
    }

    CHECK_EQ(scene.aliveEntities.size(), static_cast<size_t>(1));
    CHECK_TRUE(scene.aliveEntities.contains(baseE));

    std::ifstream inJson(dir + "/feedback.jsonl", std::ios::binary);
    std::string line;
    int n = 0;
    std::vector<std::string> remarks;
    while (std::getline(inJson, line)) {
        if (line.empty()) continue;
        ++n;
        gamejson::Value v;
        std::string err;
        CHECK_TRUE(gamejson::Value::parse(line, v, &err));
        CHECK_EQ(v.get("seq").asInt(0), n);
        remarks.push_back(v.get("remark").asString("<missing>"));
    }
    inJson.close();
    CHECK_EQ(n, 2);
    CHECK_TRUE(remarks[0] == "abc沙");
    CHECK_TRUE(remarks[1].empty());
    std::filesystem::remove_all(dir);
}
