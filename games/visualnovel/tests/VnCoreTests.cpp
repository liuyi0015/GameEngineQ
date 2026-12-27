#include "TestFramework.h"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <SDL3_ttf/SDL_ttf.h>

#include "LuaRuntime.h"
#include "core/Json.h"
#include "core/SurfaceLoader.h"
#include "core/VnCommands.h"
#include "core/VnRuntime.h"
#include "core/VnScriptLoader.h"
#include "core/VnStateJson.h"
#include "ecs/BaseComponents.h"
#include "ecs/Scene.h"
#include "ecs/Util.h"
#include "ecs/comps/RenderComponents.h"
#include "ecs/util/TransformSceneUtil.h"
#include "ecs/systems/soft-render-blueprint/SoftRenderSystem.h"
#include "render/VnEntityFactory.h"
#include "render/VnResourceStore.h"

namespace {
    std::string scriptPath(const std::string& fileName) {
        const std::string rel = "assets/scripts/" + fileName;
        if (std::filesystem::exists(rel)) return rel;
        return "../../games/visualnovel/assets/scripts/" + fileName;
    }

    std::vector<std::string> allScriptFiles() {
        return {
            scriptPath("other_scripts.lua"),
            scriptPath("game1_scripts.lua"),
            scriptPath("poetry_demo.lua"),
            scriptPath("test_scripts.lua"),
        };
    }

    std::string scriptDirPath() {
        const std::string rel = "assets/scripts";
        return std::filesystem::exists(rel + "/helpers.lua")
            ? rel : "../../games/visualnovel/assets/scripts";
    }

    bool loadTestScripts(vn::VnScriptMap& out) {
        const int top = lua_gettop(LuaRuntime::getInstance().state());
        (void)top;
        auto& rt = LuaRuntime::getInstance();
        std::string err;
        if (!rt.open(&err)) return false;
        return vn::loadVnScriptsFromLuaFiles(rt.state(), allScriptFiles(), scriptDirPath(), out, &err);
    }
}

TEST_CASE("vn/json parse dump utf8 escapes and surrogates") {
    const std::string src =
        "{\"title\":\"视觉小说 \\\"测试\\\"\\n第二行\",\"emoji\":\"\\uD83D\\uDE00\","
        "\"arr\":[1, 2.5, true, false, null],\"obj\":{\"k\":-12}}";
    vnjson::Value v;
    std::string err;
    CHECK_TRUE(vnjson::Value::parse(src, v, &err));
    CHECK_EQ(v.get("title").asString(), std::string("视觉小说 \"测试\"\n第二行"));
    CHECK_EQ(v.get("emoji").asString(), std::string("😀"));
    CHECK_EQ(static_cast<int>(v.get("arr").arr.size()), 5);
    CHECK_EQ(v.get("obj").get("k").asInt(), -12);

    const std::string dumped = v.dump(2);
    vnjson::Value again;
    CHECK_TRUE(vnjson::Value::parse(dumped, again, &err));
    CHECK_EQ(again.get("title").asString(), v.get("title").asString());
    CHECK_EQ(again.get("emoji").asString(), v.get("emoji").asString());
    CHECK_TRUE(again.get("arr").arr[1].asNumber() == 2.5);
}

TEST_CASE("vn/state json roundtrip preserves full scene state") {
    vn::VnState s;
    s.scriptTable = "meet_liuying";
    s.nextScriptIndex = 7;
    vn::ResourceDecl rd;
    rd.type = "texture"; rd.id = "流萤"; rd.path = "assets/images/char/流萤.jpg";
    s.resourceDeclarations.push_back(rd);

    vn::DrawInfoData d;
    d.id = "流萤"; d.layer = vn::layer::foreground; d.order = 3; d.textureId = "流萤";
    d.transform.dst = {600, 200, 400, 600};
    d.transform.src = {10, 20, 300, 500};
    d.transform.srcExplicit = true;
    d.transform.r = 35.5f; d.transform.center = {50, 60}; d.transform.flip = true;
    d.color = {1.0f, 0.8f, 0.6f, 0.45f}; d.enabled = true;
    s.drawInfos.push_back(d);

    s.dialogue.type = "menu";
    s.dialogue.options = {{"向她告白", "confess_liuying"}, {"做朋友", "friend_liuying"}};
    s.dialogue.text = "选择：做朋友";

    vn::AnimData a;
    a.id = "anim1"; a.drawInfoId = "流萤"; a.objectPath = "transform.dstrect.x";
    a.remainingTime = 1.25; a.duration = 2.0; a.calculatorType = "easeOutQuad";
    a.calculatorArgs = {-200, 600}; a.loop = false;
    s.animations.push_back(a);

    const auto j = vn::stateToJson(s);
    const std::string dumped = j.dump(0);
    vnjson::Value parsed;
    std::string err;
    CHECK_TRUE(vnjson::Value::parse(dumped, parsed, &err));
    const vn::VnState restored = vn::stateFromJson(parsed);
    CHECK_TRUE(restored == s);
}

TEST_CASE("vn/script loader loads real lua scripts into C++ command structs") {
    vn::VnScriptMap scripts;
    std::string err;
    auto& rt = LuaRuntime::getInstance();
    CHECK_TRUE(rt.open(&err));
    CHECK_TRUE(vn::loadVnScriptsFromLuaFiles(rt.state(), allScriptFiles(), scriptDirPath(), scripts, &err));

    CHECK_TRUE(scripts.size() >= 20);
    CHECK_TRUE(scripts.count("onboot_script") == 1);
    CHECK_TRUE(scripts.count("preStory1") == 1);
    CHECK_TRUE(scripts.count("meet_liuying") == 1);
    CHECK_TRUE(scripts.count("intro") == 1);
    CHECK_TRUE(scripts.count("jingyesi") == 1);
    CHECK_TRUE(scripts.count("script1") == 1);
    CHECK_EQ(scripts["fortest"].size(), static_cast<size_t>(20000)); // 10000 句 say + 10000 pause

    // 验证菜单命令解析出中文文本与跳转目标
    const auto& meetSteps = scripts["meet_liuying"];
    bool foundMenu = false;
    for (const auto& c : meetSteps) {
        if (c.cmd == "menu") {
            foundMenu = true;
            CHECK_EQ(c.options.size(), static_cast<size_t>(2));
            CHECK_EQ(c.options[0].text, std::string("向她告白"));
            CHECK_EQ(c.options[0].nextScript, std::string("confess_liuying"));
            CHECK_EQ(c.options[1].nextScript, std::string("friend_liuying"));
        }
        if (c.cmd == "show" && c.drawInfo.id == "流萤") {
            CHECK_NEAR(c.drawInfo.transform.dst.w, 400.0f, 0.001f);
            CHECK_NEAR(c.drawInfo.transform.dst.h, 600.0f, 0.001f);
            CHECK_EQ(c.drawInfo.textureId, std::string("流萤"));
        }
    }
    CHECK_TRUE(foundMenu);
}

TEST_CASE("vn/runtime onboot wait timers and mainmenu screen request") {
    vn::VnRuntime rt;
    CHECK_TRUE(loadTestScripts(rt.scripts));
    CHECK_TRUE(rt.startScript("onboot_script", true));

    rt.update(0.016); // 当帧连续执行 preload + show + fadeIn，直到 wait(1.5)
    CHECK_NEAR(rt.waitingTime, 1.5, 0.01);
    CHECK_TRUE(rt.state.animations.size() == 1);
    CHECK_EQ(rt.state.drawInfos.size(), static_cast<size_t>(1));

    rt.update(0.8); // 仍在等待，未执行后续淡出
    CHECK_TRUE(rt.state.animations.size() == 1);
    CHECK_EQ(rt.state.drawInfos[0].id, std::string("logo"));

    rt.update(0.8); // 累计 1.6s > 1.5s：推进到 fadeOut + wait(1.0)
    CHECK_TRUE(rt.waitingTime > 0.5);

    rt.update(1.1); // 推进到 remove + screen("mainmenu")
    CHECK_EQ(rt.state.drawInfos.size(), static_cast<size_t>(0));
    CHECK_EQ(rt.uiRequest, std::string("mainmenu"));
}

TEST_CASE("vn/runtime dialogue flow branch choice rollback and history jump") {
    vn::VnRuntime rt;
    CHECK_TRUE(loadTestScripts(rt.scripts));
    CHECK_TRUE(rt.startScript("meet_liuying", true));

    rt.update(0.016); // 立绘滑入 + say + pause 在同一帧连续执行后停住
    CHECK_TRUE(rt.pausing);
    CHECK_EQ(rt.state.dialogue.type, std::string("dialogueBox"));
    CHECK_EQ(rt.state.dialogue.word, std::string("啊，是你呀！好久不见~"));
    CHECK_EQ(rt.historyLog.size(), static_cast<size_t>(1));
    CHECK_EQ(rt.state.drawInfos.size(), static_cast<size_t>(1));

    rt.continueGame();
    rt.update(0.016);
    CHECK_EQ(rt.state.dialogue.word, std::string("看着流萤温柔的笑容，你的心跳不由自主地加快了。"));
    CHECK_EQ(rt.historyLog.size(), static_cast<size_t>(2));

    rt.continueGame();
    rt.update(0.016);
    CHECK_EQ(rt.state.dialogue.word, std::string("（深呼吸）是时候说出来了..."));
    CHECK_EQ(rt.historyLog.size(), static_cast<size_t>(3));

    // 进入菜单并选“邀请她做朋友” -> friend_liuying
    rt.continueGame();
    rt.update(0.016);
    CHECK_EQ(rt.state.dialogue.type, std::string("menu"));
    CHECK_TRUE(rt.pausing);
    CHECK_TRUE(rt.chooseOption(1));
    rt.update(0.016);
    CHECK_EQ(rt.state.dialogue.type, std::string("dialogueBox"));
    CHECK_EQ(rt.state.dialogue.word, std::string("「流萤，我们做朋友吧！一起出去玩怎么样？」"));
    CHECK_EQ(rt.state.scriptTable, std::string("friend_liuying"));

    // 单步回滚：回到朋友线第一句之前的菜单状态
    CHECK_TRUE(rt.rollback());
    CHECK_EQ(rt.state.dialogue.type, std::string("menu"));
    CHECK_EQ(rt.state.scriptTable, std::string("meet_liuying"));

    // 直接跳到第 0 条历史：恢复第一句台词画面，下次更新自动停在 pause 后玩家再点可继续前进
    CHECK_TRUE(rt.rollbackToHistory(0));
    CHECK_EQ(rt.state.dialogue.word, std::string("啊，是你呀！好久不见~"));
    CHECK_EQ(rt.state.drawInfos.size(), static_cast<size_t>(1));
    rt.update(0.016);
    CHECK_TRUE(rt.pausing);
    rt.continueGame();
    rt.update(0.016);
    CHECK_EQ(rt.state.dialogue.word, std::string("看着流萤温柔的笑容，你的心跳不由自主地加快了。"));

    // quit 特殊选项：poetry ending 的退出分支
    vn::VnCommand menuCmd;
    menuCmd.cmd = "menu";
    menuCmd.options = {{"退出", "quit"}};
    rt.scripts["test_quit_menu"] = {menuCmd};
    rt.startScript("test_quit_menu", true);
    rt.update(0.016);
    CHECK_TRUE(rt.chooseOption(0));
    CHECK_TRUE(rt.quitRequested);
}

TEST_CASE("vn/runtime save and load json file restores exact snapshot") {
    vn::VnRuntime rt;
    CHECK_TRUE(loadTestScripts(rt.scripts));
    CHECK_TRUE(rt.startScript("meet_liuying", true));
    rt.update(0.016);

    const std::string tmp = "vn_test_slot_save.json";
    std::string err;
    CHECK_TRUE(rt.saveToFile(tmp, &err));

    rt.continueGame();
    rt.update(0.016);
    const std::string laterLine = rt.state.dialogue.word;
    CHECK_FALSE(laterLine == std::string("啊，是你呀！好久不见~"));

    CHECK_TRUE(rt.loadFromFile(tmp, &err));
    CHECK_EQ(rt.state.dialogue.word, std::string("啊，是你呀！好久不见~"));
    CHECK_EQ(rt.historyLog.size(), static_cast<size_t>(1));

    // 读档后再跑帧推进，必须仍停在原存档那句台词上（不能因越过 pause 索引多跳一句）
    rt.update(0.016);
    CHECK_TRUE(rt.pausing);
    CHECK_EQ(rt.state.dialogue.word, std::string("啊，是你呀！好久不见~"));
    rt.continueGame();
    rt.update(0.016);
    CHECK_EQ(rt.state.dialogue.word, laterLine);

    // 文件不存在时报错返回 false 不崩溃
    CHECK_FALSE(rt.loadFromFile("vn_no_such_save_file_12345.json", &err));
    std::filesystem::remove(tmp);
}

TEST_CASE("vn/entity uniform ECS construction and offscreen soft-render thumbnail PNG") {
    if (!TTF_WasInit()) CHECK_TRUE(TTF_Init());
    vn::VnResourceStore res;
    CHECK_TRUE(res.initDefaults());

    ecs::Scene scene;
    // 红色纯方块（2d_tint 材质 + 引擎内置白图 surface=nullptr + 变换）放在屏幕正中，不分配任何白图 surface
    Entity redBox = vn::entity::createColorRect(&scene, 760, 340, 400, 400,
                                                vn::Color4{1.0f, 0.0f, 0.0f, 1.0f}, 1, true);
    Entity label = vn::entity::createColorRect(&scene, 0, 0, 40, 40,
                                               vn::Color4{0.0f, 0.0f, 1.0f, 1.0f}, 2, true);

    // 校验实体上的组件与材质键（非直绘，全部是普通 ECS 组件）
    CHECK_TRUE(ecs::getComponentPtr<Drawable2DFlag>(&scene, redBox) != nullptr);
    CHECK_TRUE(ecs::getComponentPtr<Transform2DComp>(&scene, redBox) != nullptr);
    CHECK_TRUE(ecs::getComponentPtr<Drawable2DFlag>(&scene, label) != nullptr);
    const auto* drawable = ecs::getComponentPtr<Drawable2DFlag>(&scene, redBox);
    CHECK_TRUE(drawable->material.passRecipeMap.count("frag_params") == 1);

    // 同时验证文本 surface 工具（调用方创建并手动 SDL_DestroySurface 释放）与字体测量复用缓存
    TTF_Font* f = res.getFont("f1");
    CHECK_TRUE(f != nullptr);
    SDL_Surface* txtSurf = surfaceutil::renderTextSurfaceWhite(f, "测试文本", 0);
    CHECK_TRUE(txtSurf != nullptr);
    if (txtSurf != nullptr) {
        CHECK_TRUE(txtSurf->w > 10 && txtSurf->h > 10);
        SDL_DestroySurface(txtSurf);
    }
    int mw = 0, mh = 0;
    CHECK_TRUE(res.measureTextSize("f1", "测试文本", 0, mw, mh).empty());
    CHECK_TRUE(mw > 0 && mh > 0);
    const auto* tc = ecs::getComponentPtr<Transform2DComp>(&scene, redBox);
    // position 存旋转 pivot：默认 center=(0,0) 即 dst 左上角 -> 世界 (760-960, 540-340) = (-200, +200)，
    // 局部网格顶点相对 pivot 偏移 (0..400, -400..0)，因此四边形中心落在世界原点 (0,0)。
    CHECK_NEAR(tc->transform.position.x, -200.0f, 0.01f);
    CHECK_NEAR(tc->transform.position.y, 200.0f, 0.01f);

    // 离屏渲染：临时相机 + 实体场景 -> SoftRenderSystem(window=nullptr)
    Entity cam = ecs::createEntity(&scene);
    ecs::setComponent<Transform2DComp>(&scene, cam, Transform2DComp{});
    ecs::setComponent<Camera2DComp>(&scene, cam, Camera2DComp{1920.0f, 1080.0f, "default2d"});

    SoftRenderSystem soft(nullptr, 1920, 1080);
    soft.scene = &scene;
    soft.draw();
    const std::string out = "vn_offscreen_thumb_test.png";
    CHECK_TRUE(soft.saveFramePng(out));
    soft.scene = nullptr;

    CHECK_TRUE(std::filesystem::exists(out));
    CHECK_TRUE(std::filesystem::file_size(out) > 1000);

    SDL_Surface* loaded = IMG_Load(out.c_str());
    CHECK_TRUE(loaded != nullptr);
    if (loaded != nullptr) {
        Uint8 r = 0, g = 0, b = 0, a = 0;
        CHECK_TRUE(SDL_ReadSurfacePixel(loaded, loaded->w / 2, loaded->h / 2, &r, &g, &b, &a));
        CHECK_TRUE(r > 180);
        CHECK_TRUE(g < 60);
        CHECK_TRUE(b < 60);
        // 左上角背景未被方块覆盖（非红色）
        Uint8 r0 = 0, g0 = 0, b0 = 0, a0 = 0;
        SDL_ReadSurfacePixel(loaded, 20, 20, &r0, &g0, &b0, &a0);
        CHECK_FALSE(r0 > 180 && g0 < 60 && b0 < 60);
        SDL_DestroySurface(loaded);
    }
    std::filesystem::remove(out);
}
