#include "VnUiController.h"

#include <algorithm>
#include <cmath>
#include <iostream>

#include <SDL3/SDL.h>

#include "UiComponents.h"
#include "ecs/BaseComponents.h"
#include "ecs/Util.h"
#include "ecs/comps/RenderComponents.h"
#include "ecs/util/TransformSceneUtil.h"
#include "ecs/systems/soft-render-blueprint/SoftRenderSystem.h"
#include "render/VnEntityFactory.h"

namespace {
    constexpr int UI_Z = 10000;          // UI 实体基础 z（背景 drawInfos 从 0 起）
    constexpr int Z_MAINMENU = UI_Z;
    constexpr int Z_DIALOGUE = UI_Z + 200;
    constexpr int Z_BAR = UI_Z + 500;
    constexpr int Z_HISTORY = UI_Z + 800;
    constexpr int Z_TOAST = UI_Z + 2000;

    constexpr float BAR_Y = 1002.0f;
    constexpr float BAR_H = 68.0f;

    vn::Color4 C(float r, float g, float b, float a = 1.0f) { return vn::Color4{r, g, b, a}; }

    glm::vec4 toVec4(const vn::Color4& c) { return glm::vec4(c.r, c.g, c.b, c.a); }

    vn::TransformData fullDst(float x, float y, float w, float h) {
        vn::TransformData t;
        t.dst = {x, y, w, h};
        t.srcExplicit = false;
        return t;
    }

    Entity addRect(ecs::Scene* scene, float x, float y, float w, float h, vn::Color4 color, int z) {
        return vn::entity::createColorRect(scene, x, y, w, h, color, z, true);
    }

    // 创建一个带 UiButtonComp 的纯色按钮背景实体（文本标签作为叠在其上方的普通四边形实体，不参与按钮命中）
    Entity addUiButton(ecs::Scene* scene, float x, float y, float w, float h,
                       vn::Color4 normalC, vn::Color4 hoverC, vn::Color4 pressC,
                       int z, int layer, const std::string& group, int userId) {
        Entity e = vn::entity::createColorRect(scene, x, y, w, h, normalC, z, true);
        UiButtonComp btn;
        btn.rect = {x, y, w, h};
        btn.group = group;
        btn.userId = userId;
        btn.normalColor = toVec4(normalC);
        btn.hoverColor = toVec4(hoverC);
        btn.pressedColor = toVec4(pressC);
        btn.layer = layer;
        btn.syncVisualColor = true;
        ecs::setComponent<UiButtonComp>(scene, e, btn);
        return e;
    }

    Entity addLabel(ecs::Scene* scene, vn::VnResourceStore* res,
                    const std::string& fontId, const std::string& text, int wrapW,
                    float x, float y, vn::Color4 color, int z,
                    float* outW = nullptr, float* outH = nullptr) {
        int w = 0, h = 0;
        SDL_Surface* surf = res->uiLabelSurface(fontId, text, wrapW, w, h);
        if (outW) *outW = static_cast<float>(w);
        if (outH) *outH = static_cast<float>(h);
        return vn::entity::createSurfaceQuad(scene, surf, static_cast<float>(w), static_cast<float>(h),
                                             fullDst(x, y, static_cast<float>(w), static_cast<float>(h)),
                                             color, z, true);
    }

    Entity addCenteredLabel(ecs::Scene* scene, vn::VnResourceStore* res,
                            const std::string& fontId, const std::string& text, int wrapW,
                            float boxX, float boxY, float boxW, float boxH,
                            vn::Color4 color, int z) {
        int w = 0, h = 0;
        SDL_Surface* surf = res->uiLabelSurface(fontId, text, wrapW, w, h);
        const float x = boxX + (boxW - static_cast<float>(w)) * 0.5f;
        const float y = boxY + (boxH - static_cast<float>(h)) * 0.5f;
        return vn::entity::createSurfaceQuad(scene, surf, static_cast<float>(w), static_cast<float>(h),
                                             fullDst(x, y, static_cast<float>(w), static_cast<float>(h)),
                                             color, z, true);
    }
}

namespace vn {

    VnUiController::VnUiController(ecs::Scene* scenePtr, VnRuntime* rt,
                                   VnResourceStore* res, SDL_Window* win)
        : scene(scenePtr), runtime(rt), resources(res), window(win),
          uiSystem(LOGICAL_W, LOGICAL_H, win) {
    }

    VnUiController::~VnUiController() {
        shutdown();
    }

    bool VnUiController::init(std::string* errorMessage) {
        uiSystem.scene = scene;
        resources->registerFont("title", "assets/fonts/a.ttf", 96.0f);
        if (!resources->loadImageTexture("main_bg_menu", "assets/images/bg/main_bg.jpg", false)) {
            if (errorMessage) *errorMessage = "主菜单背景图加载失败 assets/images/bg/main_bg.jpg";
            return false;
        }
        screenMode = ScreenMode::Boot;
        forceUiRebuild = true;
        return true;
    }

    void VnUiController::handleEvent(const SDL_Event& event) {
        uiSystem.input().handleEvent(event);
    }

    void VnUiController::shutdown() {
        if (scene != nullptr) {
            clearGroup(mainMenuEntities);
            clearGroup(dialogueEntities);
            clearGroup(barEntities);
            clearGroup(historyEntities);
            clearGroup(toastEntities);
            clearDrawEntities();
        }
        scrollPanelEntity = -1;
    }

    std::string VnUiController::screenModeName() const {
        switch (screenMode) {
            case ScreenMode::Boot: return "boot";
            case ScreenMode::MainMenu: return "mainmenu";
            case ScreenMode::Game: return "game";
            case ScreenMode::History: return "history";
        }
        return "unknown";
    }

    int VnUiController::uiEntityCount() const {
        int n = 0;
        n += static_cast<int>(mainMenuEntities.size());
        n += static_cast<int>(dialogueEntities.size());
        n += static_cast<int>(barEntities.size());
        n += static_cast<int>(historyEntities.size());
        n += static_cast<int>(toastEntities.size());
        return n;
    }

    void VnUiController::clearGroup(std::vector<Entity>& group) {
        if (scene != nullptr) {
            for (Entity e : group) {
                if (ecs::isEntityAlive(scene, e)) ecs::destroyEntity(scene, e);
            }
        }
        group.clear();
    }

    void VnUiController::clearDrawEntities() {
        if (scene != nullptr) {
            for (auto& [id, e] : drawEntities) {
                if (ecs::isEntityAlive(scene, e)) ecs::destroyEntity(scene, e);
            }
        }
        drawEntities.clear();
    }

    void VnUiController::showToast(const std::string& text, double seconds) {
        toastText = text;
        toastRemaining = seconds;
        rebuildToastIfNeeded(true);
    }

    void VnUiController::enterMainMenu() {
        screenMode = ScreenMode::MainMenu;
        forceUiRebuild = true;
        dialogueHidden = false;
        runtime->uiRequest.clear();
        // 主菜单期间冻结剧本推进，但保留 state 以便读档/重新开始时覆盖
        runtime->pausing = true;
        runtime->waitingTime = 0.0;
        clearGroup(dialogueEntities);
        clearGroup(barEntities);
        clearGroup(historyEntities);
        scrollPanelEntity = -1;
    }

    void VnUiController::startStory(const std::string& scriptName) {
        runtime->startScript(scriptName, true);
        runtime->uiRequest.clear();
        screenMode = ScreenMode::Game;
        dialogueHidden = false;
        forceUiRebuild = true;
    }

    void VnUiController::openHistory() {
        if (screenMode == ScreenMode::History) return;
        pausingBeforeHistory = runtime->pausing;
        screenMode = ScreenMode::History;
        scrollHistoryToBottomOnOpen = true;
        forceUiRebuild = true;
    }

    void VnUiController::closeHistory() {
        if (screenMode != ScreenMode::History) return;
        screenMode = ScreenMode::Game;
        runtime->pausing = pausingBeforeHistory;
        forceUiRebuild = true;
        clearGroup(historyEntities);
        scrollPanelEntity = -1;
    }

    void VnUiController::doQuickSave() {
        std::string err;
        const std::string jsonPath = "saves/slot1.json";
        const std::string pngPath = "saves/slot1.png";
        if (!runtime->saveToFile(jsonPath, &err)) {
            std::cerr << "[VN] 快速存档失败: " << err << std::endl;
            showToast("存档失败：" + err, 3.0);
            return;
        }

        // 离屏缩略图：用临时 ECS 场景 + 与主画面完全相同的实体构造函数生成实体，
        // 交给引擎现成的 SoftRenderSystem 离屏模式渲染并保存 PNG（不直绘、不依赖 GPU）。
        try {
            SoftRenderSystem thumbRenderer(nullptr, static_cast<int>(LOGICAL_W), static_cast<int>(LOGICAL_H));
            {
                ecs::Scene thumbScene; // 内层作用域保证 thumbScene 先于 thumbRenderer 析构
                thumbRenderer.scene = &thumbScene;

                Entity cam = ecs::createEntity(&thumbScene);
                ecs::setComponent<Transform2DComp>(&thumbScene, cam, Transform2DComp{});
                ecs::setComponent<Camera2DComp>(&thumbScene, cam,
                                               Camera2DComp{LOGICAL_W, LOGICAL_H, "default2d"});

                std::unordered_map<std::string, Entity> thumbEntities;
                entity::syncDrawInfoEntities(&thumbScene, runtime->state.drawInfos,
                                             thumbEntities, *resources, true, 0);
                thumbRenderer.draw();
                thumbRenderer.saveFramePng(pngPath);
                thumbRenderer.scene = nullptr;
            }
        } catch (const std::exception& e) {
            std::cerr << "[VN] 缩略图生成失败（存档 JSON 已保存）: " << e.what() << std::endl;
        }

        std::cout << "[VN] 已快速存档到 " << jsonPath << std::endl;
        showToast("已快速存档到 slot1（F7 / 主菜单读档恢复）", 2.5);
    }

    void VnUiController::doQuickLoad() {
        std::string err;
        if (!runtime->loadFromFile("saves/slot1.json", &err)) {
            std::cerr << "[VN] 读档失败: " << err << std::endl;
            showToast("读档失败：未找到有效存档 slot1", 2.5);
            return;
        }
        resources->syncResources(runtime->state.resourceDeclarations);
        screenMode = ScreenMode::Game;
        dialogueHidden = false;
        runtime->uiRequest.clear();
        forceUiRebuild = true;
        std::cout << "[VN] 已从 slot1 读档" << std::endl;
        showToast("读档成功", 2.0);
    }

    void VnUiController::handleUiRequest() {
        // 必须值拷贝：后面 clear() 的是 runtime->uiRequest，若用引用会把 req 一并清空导致永远匹配失败
        const std::string req = runtime->uiRequest;
        if (req.empty()) return;
        runtime->uiRequest.clear();
        if (req == "mainmenu") {
            enterMainMenu();
        } else if (req == "game") {
            screenMode = ScreenMode::Game;
            forceUiRebuild = true;
        }
    }

    void VnUiController::syncBackgroundEntities() {
        std::vector<DrawInfoData> bgInfos;
        bool visible = true;
        if (screenMode == ScreenMode::MainMenu) {
            bgInfos.clear();
            visible = false;
        } else if (screenMode == ScreenMode::History) {
            // 历史预览：优先显示鼠标当前悬停行的快照场景；未悬停任何行时显示当前场景
            bool foundHover = false;
            for (Entity e : historyEntities) {
                const auto* btn = ecs::getComponentPtr<UiButtonComp>(scene, e);
                if (btn != nullptr && btn->group == "hrow" && btn->hovered) {
                    const size_t histIdx = static_cast<size_t>(btn->userId);
                    if (histIdx < runtime->historyLog.size()) {
                        bgInfos = runtime->historyLog[histIdx].afterState.drawInfos;
                        foundHover = true;
                    }
                    break;
                }
            }
            if (!foundHover) bgInfos = runtime->state.drawInfos;
        } else {
            bgInfos = runtime->state.drawInfos;
        }
        entity::syncDrawInfoEntities(scene, std::move(bgInfos), drawEntities, *resources, visible, 0);
    }

    void VnUiController::rebuildMainMenuIfNeeded(bool force) {
        if (screenMode != ScreenMode::MainMenu) {
            if (!mainMenuEntities.empty()) clearGroup(mainMenuEntities);
            return;
        }
        // 按钮背景 hover 变色由 UiButtonComp 直接改材质 frag_params 完成，无需因悬停重建实体组
        if (!force && !mainMenuEntities.empty()) return;

        clearGroup(mainMenuEntities);
        const int z0 = Z_MAINMENU;
        mainMenuEntities.push_back(entity::createFromDrawInfo(
            scene, entity::makeTextDrawInfo("", layer::background, 0, "main_bg_menu", 0, 0, LOGICAL_W, LOGICAL_H),
            *resources, z0, true));

        mainMenuEntities.push_back(addRect(scene, 0, 60, LOGICAL_W, 330, C(0, 0, 0, 0.5f), z0 + 1));
        mainMenuEntities.push_back(addCenteredLabel(scene, resources, "title", "OpenVisualNovel", 0,
                                                    0, 90, LOGICAL_W, 150, C(1.0f, 0.98f, 0.92f, 1.0f), z0 + 2));
        mainMenuEntities.push_back(addCenteredLabel(scene, resources, "f2", "GameEngineQ 引擎复刻版 · 纯 C++ 运行时 + Lua 剧本", 0,
                                                    0, 270, LOGICAL_W, 60, C(0.98f, 0.93f, 0.8f, 1.0f), z0 + 3));

        const char* labels[4] = {"进入游戏", "诗词意境演示", "快速读档", "退出游戏"};
        const Color4 hoverColors[4] = {C(0.5f, 1, 0.5f, 1), C(0.6f, 0.85f, 1, 1), C(0.75f, 0.65f, 1, 1), C(1, 0.5f, 0.5f, 1)};
        const Color4 leaveColors[4] = {C(1, 1, 1, 0.9f), C(1, 1, 1, 0.9f), C(1, 1, 1, 0.9f), C(1, 1, 1, 0.9f)};
        const float bw = 440.0f, bh = 92.0f, bx = (LOGICAL_W - bw) * 0.5f;
        const float startY = 590.0f, gap = 112.0f;
        for (int i = 0; i < 4; ++i) {
            const float by = startY + i * gap;
            mainMenuEntities.push_back(addRect(scene, bx - 4, by - 4, bw + 8, bh + 8, C(0.2f, 0.2f, 0.25f, 0.6f), z0 + 4 + i * 3));
            mainMenuEntities.push_back(addUiButton(scene, bx, by, bw, bh,
                                                  leaveColors[i], hoverColors[i], hoverColors[i],
                                                  z0 + 5 + i * 3, 1, "main", i));
            mainMenuEntities.push_back(addCenteredLabel(scene, resources, "f1", labels[i], 0,
                                                        bx, by, bw, bh, C(0.08f, 0.08f, 0.12f, 1), z0 + 6 + i * 3));
        }
        mainMenuEntities.push_back(addRect(scene, 0, 1004, LOGICAL_W, 70, C(0, 0, 0, 0.5f), z0 + 18));
        mainMenuEntities.push_back(addCenteredLabel(scene, resources, "f2",
            "左键点击按钮  |  Space/左键继续剧情  |  右键或底栏打开历史  |  按 T 进入测试与压测剧本", 0,
            0, 1010, LOGICAL_W, 56, C(1, 1, 1, 0.96f), z0 + 20));
    }

    void VnUiController::rebuildDialogueIfNeeded(bool force) {
        if (screenMode != ScreenMode::Game || dialogueHidden) {
            if (!dialogueEntities.empty()) clearGroup(dialogueEntities);
            lastDialogue = DialogueData{};
            lastDialogue.type = "__hidden__";
            lastDialogueHidden = dialogueHidden;
            return;
        }

        const bool contentChanged = force || lastDialogue != runtime->state.dialogue ||
                                    lastDialogueHidden != dialogueHidden ||
                                    lastPausingState != runtime->pausing;
        if (!contentChanged) return;

        clearGroup(dialogueEntities);
        const DialogueData& d = runtime->state.dialogue;
        const int z0 = Z_DIALOGUE;

        if (d.type == "dialogueBox") {
            dialogueEntities.push_back(addRect(scene, 60, 700, 1800, 290, C(0.07f, 0.09f, 0.14f, 0.78f), z0));
            dialogueEntities.push_back(addRect(scene, 60, 700, 1800, 5, C(0.95f, 0.78f, 0.35f, 0.85f), z0 + 1));

            float bodyY = 735.0f;
            if (!d.charName.empty()) {
                float nw = 0, nh = 0;
                dialogueEntities.push_back(addLabel(scene, resources, "f3", d.charName, 0,
                                                    96, 712, C(1.0f, 0.85f, 0.45f, 1.0f), z0 + 2, &nw, &nh));
                bodyY = 776.0f;
            }
            int textW = 0, textH = 0;
            SDL_Surface* surf = resources->uiLabelSurface("f1", d.word, 1700, textW, textH);
            if (surf != nullptr && textH > 0) {
                const float maxBodyH = std::min(static_cast<float>(textH), 196.0f);
                TransformData t{};
                t.dst = {96, bodyY, static_cast<float>(textW), maxBodyH};
                t.src = {0.0f, 0.0f, static_cast<float>(textW), maxBodyH};
                t.srcExplicit = true;
                dialogueEntities.push_back(entity::createSurfaceQuad(
                    scene, surf, static_cast<float>(textW), static_cast<float>(textH), t,
                    C(0.95f, 0.97f, 1.0f, 1.0f), z0 + 3, true));
            }
            if (runtime->pausing) {
                dialogueEntities.push_back(addCenteredLabel(scene, resources, "f2", "▼", 0,
                                                            1770, 936, 60, 50, C(1.0f, 0.85f, 0.45f, 0.9f), z0 + 4));
            }
        } else if (d.type == "nvl") {
            dialogueEntities.push_back(addRect(scene, 0, 0, LOGICAL_W, LOGICAL_H, d.nvlBgColor, z0));
            int tw = 0, th = 0;
            SDL_Surface* surf = resources->uiLabelSurface("f1", d.text, static_cast<int>(d.nvlWrapWidth), tw, th);
            if (surf != nullptr && tw > 0 && th > 0) {
                const float wrapW = d.nvlWrapWidth > 0 ? d.nvlWrapWidth : 1600.0f;
                const float x = (LOGICAL_W - wrapW) * 0.5f;
                dialogueEntities.push_back(entity::createSurfaceQuad(
                    scene, surf, static_cast<float>(tw), static_cast<float>(th),
                    fullDst(x, d.nvlYOffset, static_cast<float>(tw), static_cast<float>(th)),
                    d.nvlTextColor, z0 + 1, true));
            }
        } else if (d.type == "menu") {
            for (size_t i = 0; i < d.options.size(); ++i) {
                const float bx = (LOGICAL_W - d.menuWidth) * 0.5f;
                const float by = d.menuStartY + static_cast<float>(i) * d.menuSpacing;
                const int zi = z0 + static_cast<int>(i) * 3;
                dialogueEntities.push_back(addRect(scene, bx - 4, by - 4, d.menuWidth + 8, d.menuHeight + 8,
                                                   C(0.15f, 0.15f, 0.2f, 0.5f), zi));
                dialogueEntities.push_back(addUiButton(scene, bx, by, d.menuWidth, d.menuHeight,
                                                       d.optionBoxLeave, d.optionBoxHover, d.optionBoxHover,
                                                       zi + 1, 10, "option", static_cast<int>(i)));
                dialogueEntities.push_back(addCenteredLabel(scene, resources, "f1", d.options[i].text, 0,
                                                            bx, by, d.menuWidth, d.menuHeight,
                                                            d.optionTextLeave, zi + 2));
            }
        }

        lastDialogue = d;
        lastDialogueHidden = dialogueHidden;
        lastPausingState = runtime->pausing;
    }

    void VnUiController::rebuildBarIfNeeded(bool force) {
        if (screenMode != ScreenMode::Game) {
            if (!barEntities.empty()) clearGroup(barEntities);
            builtBarSig.clear();
            return;
        }
        const std::string sig = std::string(runtime->autoMode ? "1" : "0") +
            (runtime->skipMode ? "1" : "0") + (dialogueHidden ? "1" : "0");
        if (!force && sig == builtBarSig && !barEntities.empty()) return;

        clearGroup(barEntities);
        const int z0 = Z_BAR;
        barEntities.push_back(addRect(scene, 0, BAR_Y, LOGICAL_W, BAR_H, C(0.8f, 0.5f, 0.7f, 0.62f), z0));

        const char* ids[7] = {"mainmenu", "rollback", "history", "hide", "auto", "skip", "save"};
        const char* labels[7] = {"主菜单", "回滚", "历史", dialogueHidden ? "显示对话" : "隐藏对话",
                                 runtime->autoMode ? "自动中" : "自动",
                                 runtime->skipMode ? "跳过中" : "跳过", "快速存档"};
        const float bw = 224.0f, bh = 54.0f, gap = 26.0f;
        const float totalW = 7 * bw + 6 * gap;
        const float startX = (LOGICAL_W - totalW) * 0.5f;
        const float by = BAR_Y + (BAR_H - bh) * 0.5f;
        for (int i = 0; i < 7; ++i) {
            (void)ids[i];
            const bool active = (i == 3 && dialogueHidden) || (i == 4 && runtime->autoMode) || (i == 5 && runtime->skipMode);
            const Color4 normalC = active ? C(0.28f, 0.62f, 0.42f, 0.95f) : C(0.18f, 0.14f, 0.25f, 0.85f);
            const Color4 hoverC = active ? C(0.36f, 0.75f, 0.52f, 1.0f) : C(0.38f, 0.30f, 0.55f, 0.96f);
            const Color4 pressC = active ? C(0.2f, 0.48f, 0.32f, 1.0f) : C(0.12f, 0.09f, 0.18f, 0.98f);
            const float bx = startX + i * (bw + gap);
            barEntities.push_back(addUiButton(scene, bx, by, bw, bh, normalC, hoverC, pressC,
                                              z0 + 1 + i * 2, 0, "bar", i));
            barEntities.push_back(addCenteredLabel(scene, resources, "f2", labels[i], 0,
                                                   bx, by, bw, bh, C(1.0f, 0.97f, 1.0f, 1.0f), z0 + 2 + i * 2));
        }
        builtBarSig = sig;
    }

    void VnUiController::rebuildHistoryIfNeeded(bool force) {
        if (screenMode != ScreenMode::History) {
            if (!historyEntities.empty()) clearGroup(historyEntities);
            scrollPanelEntity = -1;
            builtHistoryScroll = -1.0f;
            return;
        }

        std::vector<HistoryRow> rows;
        float totalHeight = 0.0f;
        std::string lastText;
        const int wrapW = static_cast<int>(historyPanel.w - 64.0f);
        for (size_t i = 0; i < runtime->historyLog.size(); ++i) {
            const std::string& txt = runtime->historyLog[i].displayText;
            if (txt.empty() || txt == lastText) continue;
            lastText = txt;
            int w = 0, h = 0;
            SDL_Surface* surf = resources->uiLabelSurface("f2", txt, wrapW, w, h);
            HistoryRow row;
            row.historyIndex = i;
            row.text = txt;
            row.yOffset = totalHeight;
            row.height = h > 0 ? static_cast<float>(h) : 36.0f;
            row.surface = surf;
            row.surfaceW = static_cast<float>(w);
            row.surfaceH = static_cast<float>(h);
            totalHeight += row.height + 16.0f;
            rows.push_back(std::move(row));
        }

        const float backX = 100, backY = 70, backW = 190, backH = 64;
        if (force || historyEntities.empty()) {
            clearGroup(historyEntities);
            const int z0 = Z_HISTORY;
            historyEntities.push_back(addRect(scene, 0, 0, LOGICAL_W, LOGICAL_H, C(0.03f, 0.04f, 0.08f, 0.42f), z0));
            historyEntities.push_back(addRect(scene, historyPanel.x - 4, historyPanel.y - 4,
                                              historyPanel.w + 8, historyPanel.h + 8, C(0.9f, 0.85f, 0.7f, 0.8f), z0 + 1));
            Entity panelBg = addRect(scene, historyPanel.x, historyPanel.y,
                                     historyPanel.w, historyPanel.h, C(1, 1, 1, 0.76f), z0 + 2);
            UiScrollViewComp sv;
            sv.viewport = {historyPanel.x, historyPanel.y, historyPanel.w, historyPanel.h};
            sv.contentHeight = totalHeight;
            sv.wheelStep = 70.0f;
            ecs::setComponent<UiScrollViewComp>(scene, panelBg, sv);
            scrollPanelEntity = panelBg;
            historyEntities.push_back(panelBg);

            historyEntities.push_back(addCenteredLabel(scene, resources, "title", "历史记录", 0,
                                                       historyPanel.x, 42, historyPanel.w, 120,
                                                       C(1.0f, 0.97f, 0.9f, 1), z0 + 3));
            historyEntities.push_back(addUiButton(scene, backX, backY, backW, backH,
                                                  C(0.9f, 0.95f, 1.0f, 0.9f), C(0.5f, 1.0f, 0.5f, 0.98f), C(0.4f, 0.85f, 0.4f, 1.0f),
                                                  z0 + 4, 21, "back", 0));
            historyEntities.push_back(addCenteredLabel(scene, resources, "f2", "返回游戏", 0,
                                                       backX, backY, backW, backH,
                                                       C(0.05f, 0.1f, 0.15f, 1), z0 + 5));
            historyEntities.push_back(addRect(scene, 640, 1022, 1220, 52, C(0.03f, 0.04f, 0.08f, 0.65f), z0 + 5));
            historyEntities.push_back(addCenteredLabel(scene, resources, "f2",
                "滚轮滚动 · 悬停左侧预览场景 · 点击行回溯 · 右键返回", 0,
                640, 1022, 1220, 52, C(1.0f, 0.96f, 0.85f, 0.98f), z0 + 6));
        }

        UiScrollViewComp* sv = scrollPanelEntity >= 0 && ecs::isEntityAlive(scene, scrollPanelEntity)
            ? ecs::getComponentPtr<UiScrollViewComp>(scene, scrollPanelEntity) : nullptr;
        if (sv == nullptr) return;
        sv->viewport = {historyPanel.x, historyPanel.y, historyPanel.w, historyPanel.h};
        sv->contentHeight = totalHeight;
        if (scrollHistoryToBottomOnOpen) {
            sv->scrollOffset = sv->maxScroll();
            scrollHistoryToBottomOnOpen = false;
        }
        sv->scrollOffset = sv->clampOffset(sv->scrollOffset);

        const bool rowsChanged = force || std::fabs(builtHistoryScroll - sv->scrollOffset) > 0.01f ||
            builtHistoryTotal != totalHeight || lastHistorySize != runtime->historyLog.size();
        builtHistoryScroll = sv->scrollOffset;
        builtHistoryTotal = totalHeight;
        lastHistorySize = runtime->historyLog.size();
        if (!rowsChanged) return;

        // 只重建行区实体（保留外层面板/标题/返回按钮/提示条共 8 个固定实体，避免滚动时重建框架和滚动组件）
        constexpr size_t kFixedHistoryEntities = 8;
        for (size_t i = historyEntities.size(); i > kFixedHistoryEntities; --i) {
            Entity e = historyEntities[i - 1];
            if (ecs::isEntityAlive(scene, e)) ecs::destroyEntity(scene, e);
        }
        historyEntities.resize(kFixedHistoryEntities);

        const int z0 = Z_HISTORY;
        if (rows.empty()) {
            historyEntities.push_back(addCenteredLabel(scene, resources, "f2", "（暂无历史记录）", 0,
                                                       historyPanel.x, historyPanel.y, historyPanel.w, historyPanel.h,
                                                       C(0.2f, 0.2f, 0.2f, 0.8f), z0 + 7));
            return;
        }

        // 行索引与 historyEntities[0..8] 的对应：原 back 提示 4 个实体占索引 5..8（4,5,6,7 见上 push 顺序），因此基础固定实体共 9 个
        for (const auto& row : rows) {
            float rowScreenY = 0.0f, visH = 0.0f, srcY = 0.0f;
            // 外扩 8px 内边距，避免首末行顶到边框切字
            UiScrollViewComp innerView = *sv;
            innerView.viewport.y = historyPanel.y + 8.0f;
            innerView.viewport.h = historyPanel.h - 16.0f;
            if (!innerView.computeVisibleClip(row.yOffset, row.height, rowScreenY, visH, srcY)) continue;
            if (row.surface == nullptr || visH <= 0.5f) continue;

            const Color4 normalBg(0.0f, 0.0f, 0.0f, 0.0f);
            const Color4 hoverBg(0.55f, 0.8f, 1.0f, 0.42f);
            historyEntities.push_back(addUiButton(scene, historyPanel.x + 8.0f, rowScreenY,
                                                  historyPanel.w - 16.0f, visH,
                                                  normalBg, hoverBg, hoverBg, z0 + 7, 20,
                                                  "hrow", static_cast<int>(row.historyIndex)));

            TransformData t{};
            t.dst = {historyPanel.x + 32.0f, rowScreenY, row.surfaceW, visH};
            t.src = {0.0f, srcY, row.surfaceW, visH};
            t.srcExplicit = true;
            historyEntities.push_back(entity::createSurfaceQuad(
                scene, row.surface, row.surfaceW, row.surfaceH, t,
                C(0.05f, 0.05f, 0.08f, 1.0f), z0 + 8, true));
        }
    }

    void VnUiController::updateToastTimer(double dt) {
        if (toastRemaining <= 0.0) return;
        toastRemaining -= dt;
        if (toastRemaining <= 0.0) {
            toastRemaining = 0.0;
            toastText.clear();
            clearGroup(toastEntities);
            builtToastText.clear();
        }
    }

    void VnUiController::rebuildToastIfNeeded(bool force) {
        if (toastText.empty() || toastRemaining <= 0.0) return;
        if (!force && toastText == builtToastText) return;
        clearGroup(toastEntities);
        int w = 0, h = 0;
        SDL_Surface* surf = resources->uiLabelSurface("f2", toastText, 1500, w, h);
        const float boxW = std::min(1600.0f, static_cast<float>(w) + 60.0f);
        const float boxH = static_cast<float>(h) + 28.0f;
        const float x = (LOGICAL_W - boxW) * 0.5f;
        toastEntities.push_back(addRect(scene, x - 3, 36 - 3, boxW + 6, boxH + 6, C(0.95f, 0.8f, 0.4f, 0.95f), Z_TOAST));
        toastEntities.push_back(addRect(scene, x, 36, boxW, boxH, C(0.06f, 0.07f, 0.12f, 0.92f), Z_TOAST + 1));
        toastEntities.push_back(addCenteredLabel(scene, resources, "f2", toastText, 1500,
                                                 x, 36, boxW, boxH, C(1.0f, 0.96f, 0.85f, 1.0f), Z_TOAST + 2));
        builtToastText = toastText;
    }

    void VnUiController::rebuildAllGroups() {
        rebuildMainMenuIfNeeded(forceUiRebuild);
        rebuildDialogueIfNeeded(forceUiRebuild);
        rebuildBarIfNeeded(forceUiRebuild);
        rebuildHistoryIfNeeded(forceUiRebuild);
        syncBackgroundEntities();
        rebuildToastIfNeeded(false);
    }

    void VnUiController::processUiActions(const VnInputFrame& keyInput, bool leftClickRaw, bool rightClickRaw) {
        (void)keyInput;
        // 1) 读取本帧 UiSystem 算出的点击按钮（先按值拷贝出 group/userId 再执行动作，防止动作销毁实体后指针悬空）
        std::vector<std::pair<std::string, int>> clicks;
        for (Entity e : uiSystem.clickedEntities()) {
            const auto* btn = ecs::getComponentPtr<UiButtonComp>(scene, e);
            if (btn != nullptr) clicks.emplace_back(btn->group, btn->userId);
        }

        if (!clicks.empty()) {
            for (const auto& [group, userId] : clicks) {
                if (group == "main" && screenMode == ScreenMode::MainMenu) {
                    if (userId == 0) startStory("start_game_script");
                    else if (userId == 1) startStory("intro");
                    else if (userId == 2) doQuickLoad();
                    else if (userId == 3) quitLocal = true;
                } else if (group == "bar" && screenMode == ScreenMode::Game) {
                    if (userId == 0) enterMainMenu();
                    else if (userId == 1) {
                        if (!runtime->rollback()) showToast("已经是最早的历史记录了", 2.0);
                        forceUiRebuild = true;
                    } else if (userId == 2) openHistory();
                    else if (userId == 3) { dialogueHidden = !dialogueHidden; forceUiRebuild = true; }
                    else if (userId == 4) {
                        runtime->autoMode = !runtime->autoMode;
                        if (runtime->autoMode) runtime->skipMode = false;
                    } else if (userId == 5) {
                        runtime->skipMode = !runtime->skipMode;
                        if (runtime->skipMode) runtime->autoMode = false;
                    } else if (userId == 6) doQuickSave();
                } else if (group == "option" && screenMode == ScreenMode::Game &&
                           runtime->state.dialogue.type == "menu" && !dialogueHidden) {
                    if (userId >= 0) runtime->chooseOption(static_cast<size_t>(userId));
                } else if (group == "back" && screenMode == ScreenMode::History) {
                    closeHistory();
                } else if (group == "hrow" && screenMode == ScreenMode::History) {
                    if (userId >= 0 && runtime->rollbackToHistory(static_cast<size_t>(userId))) {
                        closeHistory();
                        showToast("已回溯到选中的历史记录", 2.0);
                    }
                }
            }
            return;
        }

        // 2) 本帧没有点中任何按钮：处理空白点击 / 右键 / 键盘快捷键
        if (rightClickRaw) {
            if (screenMode == ScreenMode::Game) openHistory();
            else if (screenMode == ScreenMode::History) closeHistory();
        }
        if (leftClickRaw && screenMode == ScreenMode::Game) {
            // 菜单打开时点空白不推进（防穿透）；其余情况点击空白继续对话
            if (runtime->state.dialogue.type != "menu") runtime->continueGame();
        }
    }

    void VnUiController::update(double dt, const VnInputFrame& input) {
        if (scene == nullptr || runtime == nullptr || resources == nullptr) return;
        resources->uiBeginFrame();
        updateToastTimer(dt);

        // UiSystem::update 结尾会清掉 input() 的瞬时字段，先保存本帧要用到的鼠标瞬时事件
        const bool leftPressRaw = uiSystem.input().leftPressedThisFrame;
        const bool leftClickRaw = uiSystem.input().leftReleasedThisFrame;
        const bool rightClickRaw = uiSystem.input().rightReleasedThisFrame;

        // 1) 键盘与右键快捷动作（非按钮类输入）
        if (screenMode == ScreenMode::MainMenu) {
            if (input.testKeyPressed) startStory("script1");
        } else if (screenMode == ScreenMode::Game) {
            if (input.advanceKeyPressed) runtime->continueGame();
        } else if (screenMode == ScreenMode::Boot) {
            if (input.advanceKeyPressed || leftPressRaw) {
                runtime->waitingTime = 0.0;
                runtime->continueGame();
            }
        }

        // 2) 推进剧本与界面请求
        if (screenMode == ScreenMode::Boot || screenMode == ScreenMode::Game) {
            runtime->update(dt);
        }
        handleUiRequest();
        if (runtime->quitRequested) quitLocal = true;

        // 3) 同步脚本资源并确保当帧按钮/滚动组件实体已按最新状态存在
        resources->syncResources(runtime->state.resourceDeclarations);
        rebuildAllGroups();

        // 4) UiSystem 统一刷新按钮 hover/press/click、同步按钮背景色到材质、处理滚动视口滚轮（自动清输入瞬时量）
        uiSystem.update(dt);

        // 5) 处理按钮点击结果与空白点击（悬停行预览在本步骤的 syncBackgroundEntities 中读取 btn->hovered）
        processUiActions(input, leftClickRaw, rightClickRaw);

        // 6) 本帧内再次同步（动作若改变界面/选项/滚动偏移则立即重建对应组，不做延迟一帧）
        rebuildAllGroups();

        forceUiRebuild = false;
        lastBuiltMode = screenMode;

        // 7) 帧末手动释放：只回收没有任何场景实体引用的标签 surface 与退休 surface（全部在 VnResourceStore.cpp 内释放）
        resources->uiEndFrame(scene);
        resources->collectRetiredSurfaces(scene);
    }

} // namespace vn
