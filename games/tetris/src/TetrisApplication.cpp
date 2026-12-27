#include "TetrisApplication.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>

#include "TweenComponents.h"
#include "TweenSystem.h"
#include "UiComponents.h"
#include "UiSystem.h"

#include "Config.h"
#include "core/BattleJudge.h"
#include "core/Context.hpp"
#include "core/KeyBindings.h"
#include "core/ResourceManager.hpp"
#include "core/SimClock.h"
#include "core/TetrisCore.h"
#include "ecs/BaseComponents.h"
#include "ecs/Entity.h"
#include "ecs/Scene.h"
#include "ecs/SceneManager.h"
#include "ecs/Util.h"
#include "ecs/comps/RenderComponents.h"
#include "ecs/comps/TextComponents.h"
#include "ecs/systems/render-chain/SdlGpuRenderSystem.h"
#include "ecs/systems/render-chain/TextLabelSystem.h"
#include "ecs/comps/RenderComponents.h"
#include "ecs/util/TransformSceneUtil.h"
#include "input/InputState.h"

namespace {
    constexpr float BLOCK_PX = 32.0f;
    constexpr float STATUS_H = 32.0f;
    constexpr float BOARD_H = 544.0f; // 17 * 32
    constexpr double MAX_FRAME_MS = tetris::MAX_FRAME_MS;
    constexpr const char* FONT_PATH = "assets/font/1.ttf";
    constexpr const char* DATA_PATH = "assets/tetris/data";

    constexpr double COMPACT_SLIDE_SECONDS = 0.22; // 压实后 survivors 先快后慢滑动时长（秒）

    SDL_Color C(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) { return SDL_Color{r, g, b, a}; }

    bool sameColor(const SDL_Color& a, const SDL_Color& b) {
        return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
    }

    uint32_t colorKey(const SDL_Color& c) {
        return (static_cast<uint32_t>(c.r) << 24) | (static_cast<uint32_t>(c.g) << 16) |
               (static_cast<uint32_t>(c.b) << 8) | static_cast<uint32_t>(c.a);
    }

    // 估算文本像素宽度（用于 Python 中左上角/右上角对齐文字的居中补偿；居中文字不依赖此估算）。
    float approxTextWidth(const std::string& text, int fontSize) {
        float w = 0.0f;
        const float s = static_cast<float>(fontSize);
        for (size_t i = 0; i < text.size();) {
            const unsigned char b = static_cast<unsigned char>(text[i]);
            if (b < 0x80) { w += s * 0.55f; ++i; }
            else if ((b & 0xE0) == 0xC0) { w += s * 0.62f; i += 2; }
            else if ((b & 0xF0) == 0xE0) { w += s; i += 3; }
            else { w += s; i += 4; }
        }
        return w;
    }

    SDL_Scancode bindingNameToScancode(const std::string& name) {
        static const std::map<std::string, SDL_Scancode> special = {
            {"ctrl", SDL_SCANCODE_LCTRL}, {"left ctrl", SDL_SCANCODE_LCTRL}, {"right ctrl", SDL_SCANCODE_RCTRL},
            {"shift", SDL_SCANCODE_LSHIFT}, {"left shift", SDL_SCANCODE_LSHIFT}, {"right shift", SDL_SCANCODE_RSHIFT},
            {"alt", SDL_SCANCODE_LALT}, {"left alt", SDL_SCANCODE_LALT}, {"right alt", SDL_SCANCODE_RALT},
            {"esc", SDL_SCANCODE_ESCAPE}, {"escape", SDL_SCANCODE_ESCAPE},
            {"enter", SDL_SCANCODE_RETURN}, {"return", SDL_SCANCODE_RETURN},
            {"space", SDL_SCANCODE_SPACE}, {"spacebar", SDL_SCANCODE_SPACE},
        };
        const auto it = special.find(name);
        if (it != special.end()) return it->second;
        SDL_Scancode sc = SDL_GetScancodeFromName(name.c_str());
        if (sc == SDL_SCANCODE_UNKNOWN) {
            const SDL_Keycode key = SDL_GetKeyFromName(name.c_str());
            if (key != 0) sc = SDL_GetScancodeFromKey(key, nullptr);
        }
        return sc;
    }

    std::string scancodeToBindingName(SDL_Scancode sc) {
        switch (sc) {
            case SDL_SCANCODE_RETURN:
            case SDL_SCANCODE_KP_ENTER: return "enter";
            case SDL_SCANCODE_ESCAPE: return "escape";
            case SDL_SCANCODE_LCTRL: return "left ctrl";
            case SDL_SCANCODE_RCTRL: return "right ctrl";
            case SDL_SCANCODE_LSHIFT: return "left shift";
            case SDL_SCANCODE_RSHIFT: return "right shift";
            case SDL_SCANCODE_LALT: return "left alt";
            case SDL_SCANCODE_RALT: return "right alt";
            default: break;
        }
        if (sc == SDL_SCANCODE_UNKNOWN) return "unknown";
        std::string name = SDL_GetScancodeName(sc);
        for (char& ch : name) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        return name.empty() ? "unknown" : name;
    }

    int randomSeed() {
        std::random_device rd;
        return static_cast<int>(rd());
    }
}

// 实现体放在 .cpp 内聚管理，头文件仅保留 Pimpl 指针，避免内部布局变化传导到 main.cpp。
struct TetrisApplication::Impl {
    using SkillMode = tetris::SkillMode;

    struct ButtonWidgets {
        std::string text;
        float x = 0, y = 0, w = 0, h = 0;
        int fontSize = 20;
        ecs::Scene* scene = nullptr;
        Entity borderE = 0, fillE = 0, labelE = 0;

        void build(Impl& app, ecs::Scene* s, const std::string& textValue, float left, float top,
                   float width, float height, int size, bool visible = true, int zBase = 5);

        // onclick 为业务选中高亮（如正在监听的改键项）；悬停与点击命中由 UiButtonComp 提供
        void sync(Impl& app, ecs::Scene* s, bool onclick, bool visible, const std::string& newText = "");

        bool clicked() const {
            if (scene == nullptr || fillE == 0 || !ecs::isEntityAlive(scene, fillE)) return false;
            const auto* b = ecs::getComponentPtr<UiButtonComp>(scene, fillE);
            return b != nullptr && b->enabled && b->clicked;
        }
    };

    struct FixedView {
        int row = 0;
        int col = 0;
        int color = 0;
        Entity entity = 0;
    };

    struct BoardView {
        float leftPx = 0.0f;
        float topPx = 32.0f;
        std::vector<FixedView> fixedViews;
        std::array<Entity, 4> activeEntities[2]{};
        std::array<bool, 2> activeAlive{false, false};
        std::array<int, 2> activeColor{-1, -1};
        std::array<bool, 2> activeArmed{false, false};

        void destroyDynamic(ecs::Scene* s);
    };

    struct SingleSession {
        std::unique_ptr<tetris::TetrisCore> core;
        tetris::SimClock clock;
        bool paused = false;
        bool pauseIconLook = true;
        double hintElapsedMs = 0.0;
        bool hintDismissed = false;

        // 场景内固定控件实体（创建一次，按状态 Enabled 切换或改 text）
        ButtonWidgets restartBtn, menuBtn;
        Entity boardBg = 0, topBar = 0, pauseBorder = 0, pauseImg = 0;
        Entity scoreLabel = 0, skillLabel = 0, statusLabel = 0, timeLabel = 0;
        Entity toastBox = 0, toastBorder = 0, toastLabel = 0;
        Entity pausePanel = 0, pauseText = 0;
        std::vector<Entity> hintEntities;
        Entity overImage = 0, resultBar = 0, resultLine = 0;
        std::vector<Entity> decorEntities;
        BoardView boardView;
    };

    struct BattleSession {
        std::unique_ptr<tetris::TetrisCore> g1, g2;
        std::unique_ptr<tetris::BattleJudge> judge;
        SkillMode mode = SkillMode::Disabled;
        int keeptime = 60;
        bool paused = false;
        bool pauseIconLook = true;

        ButtonWidgets restartBtn, menuBtn;
        Entity pauseBorder = 0, pauseImg = 0;
        Entity timeLabel = 0, bannerLabel = 0;
        Entity pausePanel = 0, pauseText = 0;
        Entity leftResultImg = 0, rightResultImg = 0, resultBar = 0, resultLine = 0;
        std::vector<Entity> decorEntities;
        BoardView board1, board2;
    };

    enum class MenuStage { MainMenu, Players, Relation, Skill };

    // 资源与引擎对象（声明顺序保证析构函数体内先清理场景/系统，再释放 SDL_Surface）
    SDL_Window* window = nullptr;
    std::vector<std::unique_ptr<ecs::System>> ownedSystems;
    // UI 交互与纯数据补间：作为 Impl 成员手动在当前活跃场景驱动（不注册进各场景，避免跨场景重复推进）
    UiSystem uiSystem;
    TweenSystem tweenSystem;
    ecs::SceneManager sceneManager;
    std::map<std::string, std::unique_ptr<ecs::Scene>> scenes;
    std::map<std::string, Entity> sceneCameras;
    std::map<ecs::Scene*, std::vector<Entity>> trackedUi;

    std::array<SDL_Surface*, 5> blockSurfaces{};
    SDL_Surface* whiteSurface = nullptr;
    std::map<std::string, SDL_Surface*> uiImages;      // over/win/lose/logo/pause/continue 原图缓存
    std::map<uint32_t, SDL_Surface*> solidSurfaces;    // 1x1 纯色 surface 缓存（缩放画矩形/面板）

    // 当前屏幕与 SceneManager 当前场景名（一致）
    std::string currentScreen;
    float screenW = 640.0f;
    float screenH = 576.0f;
    bool quitFlag = false;
    bool running = false;

    // 本帧输入瞬时记录（来自 handleEvent，帧末清空）
    std::vector<SDL_Scancode> keyDownEvents; // 非 repeat 的 KEY_DOWN scancode 按时间顺序
    std::vector<glm::vec2> mouseClicks;      // 鼠标左键点击窗口像素坐标

    // Logo 与选择菜单状态
    double logoElapsedMs = 0.0;
    MenuStage menuStage = MenuStage::MainMenu;
    std::vector<ButtonWidgets> menuButtons;
    ButtonWidgets backButton;
    Entity menuBackButtonEntity = 0;
    std::vector<Entity> menuGroupEntities;

    // 选择流参数（对应 main.py play_flow）
    int flowPlayers = 1;
    int flowRelation = -1;
    int flowKeeptime = 60;
    SkillMode flowSkillMode = SkillMode::Disabled;

    // 时限输入框状态
    std::string timeBoxText;
    bool timeBoxFocused = true;
    std::string timeTip;
    ButtonWidgets timeStartBtn, timeBackBtn;
    Entity timeInputBorder = 0, timeInputFill = 0, timeInputLabel = 0;
    Entity timeTipLabel = 0;

    // 设置页状态
    std::array<std::string, tetris::BINDING_COUNT> settingNames{};
    int listenIdx = -1;
    std::string settingTip;
    std::array<ButtonWidgets, tetris::BINDING_COUNT> settingBtns;
    ButtonWidgets settingReturnBtn;
    Entity settingTipLabel = 0;

    // 帮助页
    ButtonWidgets helpReturnBtn;

    // 游戏会话
    std::optional<SingleSession> single;
    std::optional<BattleSession> battle;

    // ---------- 基础构建/组件修改工具 ----------
    ecs::Scene* ensureScene(const std::string& name, float captureW, float captureH);
    Entity track(ecs::Scene* s, Entity e);
    void clearTracked(ecs::Scene* s);
    SDL_Surface* solidSurface(SDL_Color c);
    SDL_Surface* loadUiImage(const std::string& key, const std::string& fileName);

    glm::vec2 centerForRect(float left, float top, float w, float h) const {
        return glm::vec2(left + w * 0.5f - screenW * 0.5f, screenH * 0.5f - (top + h * 0.5f));
    }
    glm::vec2 centerForPoint(float px, float py) const {
        return glm::vec2(px - screenW * 0.5f, screenH * 0.5f - py);
    }
    glm::vec2 worldForCell(const BoardView& bv, int row, int col) const {
        const float px = bv.leftPx + static_cast<float>(col) * BLOCK_PX + BLOCK_PX * 0.5f;
        const float py = bv.topPx + static_cast<float>(row) * BLOCK_PX + BLOCK_PX * 0.5f;
        return centerForPoint(px, py);
    }

    Entity makeRect(ecs::Scene* s, float left, float top, float w, float h, SDL_Color color, int zOrder, bool visible = true);
    Entity makeImage(ecs::Scene* s, SDL_Surface* img, float left, float top, float targetW, float targetH, int zOrder, bool visible = true);
    Entity makeLabel(ecs::Scene* s, const std::string& text, float centerPxX, float centerPxY, int fontSize,
                     SDL_Color color, int zOrder = 20, bool visible = true);

    void setEnabled(ecs::Scene* s, Entity e, bool enabled);
    void setRectColor(ecs::Scene* s, Entity e, SDL_Color color);
    void setImageSurface(ecs::Scene* s, Entity e, SDL_Surface* img, float targetW, float targetH);
    void setLabelText(ecs::Scene* s, Entity e, const std::string& text);
    void setLabelColor(ecs::Scene* s, Entity e, SDL_Color color);
    void setLabelPosition(ecs::Scene* s, Entity e, float centerPxX, float centerPxY);
    void setEntitiesVisible(ecs::Scene* s, const std::vector<Entity>& list, bool visible);
    void getMousePixel(float& mx, float& my) const;

    Entity spawnBlockEntity(ecs::Scene* s, const BoardView& bv, int row, int col, int color, bool useWhite);

    // 屏幕切换与构建
    void switchScreen(const std::string& sceneName, float w, float h, const std::string& caption);
    void enterLogo();
    void enterMenuStage(MenuStage stage);
    void enterTimeInput();
    void enterSettings();
    void enterHelp();
    void enterSingleSession(int playerCount, SkillMode mode);
    void enterBattleSession(SkillMode mode, int keeptime);
    void rebuildSingleSessionWidgets(const std::string& caption);
    void rebuildBattleSessionWidgets(const std::string& caption);

    tetris::BoardConfig makeBoardConfigForSingle(int playerCount, SkillMode mode, uint32_t seed) const;
    tetris::BoardConfig makeBoardConfigForSingleKeys(const std::array<int, 5>& k0,
                                                     const std::array<int, 5>& k1,
                                                     int playerCount, SkillMode mode, uint32_t seed, bool fallback) const;
    tetris::KeyInputState collectKeyInput() const;

    // 每帧各屏幕逻辑
    void updateLogo(double dtMs);
    void updateMenu();
    void updateTimeInput();
    void updateSettings();
    void updateHelp();
    void updateSingleSession(double dtMs);
    void updateBattleSession(double dtMs);

    // 棋盘视图同步与结算/提示 UI 同步
    void buildDecorRects(ecs::Scene* s, float leftPx, float topPx, SDL_Color bgColor, std::vector<Entity>& outList);
    void syncBoardView(ecs::Scene* s, BoardView& bv, const tetris::TetrisCore& core, double dtMs);
    void syncSingleVisuals(double dtMs);
    void syncBattleVisuals(double dtMs);

    // 流程动作
    void selectMenuChoice(int choice);
    void backFromMenu();
    void leaveSessionToMenu();
    bool keyDownThisFrame(SDL_Scancode sc) const;
};

// ================= UI 与场景基础实现 =================

void TetrisApplication::Impl::ButtonWidgets::build(Impl& app, ecs::Scene* s, const std::string& textValue,
                                                  float left, float top, float width, float height,
                                                  int size, bool visible, int zBase) {
    text = textValue;
    x = left; y = top; w = width; h = height; fontSize = size;
    scene = s;
    borderE = app.makeRect(s, x - 5, y - 5, w + 10, h + 10, C(0, 150, 70), zBase, visible);
    fillE = app.makeRect(s, x, y, w, h, C(140, 255, 255), zBase + 1, visible);
    labelE = app.makeLabel(s, text, x + w * 0.5f, y + h * 0.5f, fontSize, C(0, 0, 0), zBase + 2, visible);

    // 挂 UiButtonComp 到填充矩形上：命中热区沿用原 ±5px 外扩（与边框同大），颜色仍由 setRectColor 管理
    UiButtonComp btn;
    btn.rect = {x - 5.0f, y - 5.0f, w + 10.0f, h + 10.0f};
    btn.enabled = visible;
    btn.syncVisualColor = false;
    ecs::setComponent<UiButtonComp>(s, fillE, btn);
}

void TetrisApplication::Impl::ButtonWidgets::sync(Impl& app, ecs::Scene* s, bool onclick,
                                                 bool visible, const std::string& newText) {
    if (!newText.empty() && newText != text) text = newText;
    auto* btn = ecs::getComponentPtr<UiButtonComp>(s, fillE);
    const bool hovered = visible && btn != nullptr && btn->hovered;
    const SDL_Color fill = onclick ? C(40, 120, 255) : (hovered ? C(170, 255, 255) : C(140, 255, 255));
    app.setRectColor(s, fillE, fill);
    app.setLabelText(s, labelE, text);
    app.setEnabled(s, borderE, visible);
    app.setEnabled(s, fillE, visible);
    app.setEnabled(s, labelE, visible);
    if (btn != nullptr) btn->enabled = visible;
}

ecs::Scene* TetrisApplication::Impl::ensureScene(const std::string& name, float captureW, float captureH) {
    if (scenes.count(name)) return scenes[name].get();

    auto scene = std::make_unique<ecs::Scene>();
    ecs::Scene* raw = scene.get();

    const Entity cam = ecs::createEntity(raw);
    ecs::setComponent<ecs::Enabled>(raw, cam, ecs::Enabled{true});
    ecs::setComponent<Transform2DComp>(raw, cam,
        Transform2DComp{Transform2D{glm::vec2(0.0f, 0.0f), 0.0f, glm::vec2(1.0f, 1.0f)}, nullptr});
    ecs::setComponent<Camera2DComp>(raw, cam, Camera2DComp{captureW, captureH, "swapchain"});
    sceneCameras[name] = cam;

    ecs::ExecutionOrders renderOrders;
    renderOrders.draw_order = 100;
    for (const auto& sysPtr : ownedSystems) {
        if (auto* rs = dynamic_cast<SdlGpuRenderSystem*>(sysPtr.get())) {
            ecs::addSystem(raw, rs, renderOrders);
        }
    }
    ecs::ExecutionOrders textOrders;
    textOrders.update_order = 10;
    for (const auto& sysPtr : ownedSystems) {
        if (auto* ts = dynamic_cast<TextLabelSystem*>(sysPtr.get())) {
            ecs::addSystem(raw, ts, textOrders);
        }
    }

    sceneManager.registerScene(name, raw);
    scenes[name] = std::move(scene);
    return raw;
}

Entity TetrisApplication::Impl::track(ecs::Scene* s, Entity e) {
    trackedUi[s].push_back(e);
    return e;
}

void TetrisApplication::Impl::clearTracked(ecs::Scene* s) {
    // 该场景只包含本屏幕创建的实体（静态 UI + 动态方块）和一个 2D 相机；
    // 统一销毁相机以外的所有存活实体，保证任何切屏/重开路径都不遗留旧方块或旧标签。
    const std::vector<Entity> aliveCopy(s->aliveEntities.begin(), s->aliveEntities.end());
    for (Entity e : aliveCopy) {
        if (!ecs::isEntityAlive(s, e)) continue;
        if (ecs::getComponentPtr<Camera2DComp>(s, e) != nullptr) continue; // 保留场景相机
        ecs::destroyEntity(s, e);
    }
    trackedUi[s].clear();
}

SDL_Surface* TetrisApplication::Impl::solidSurface(SDL_Color c) {
    const uint32_t key = colorKey(c);
    const auto it = solidSurfaces.find(key);
    if (it != solidSurfaces.end()) return it->second;
    SDL_Surface* s = SDL_CreateSurface(1, 1, SDL_PIXELFORMAT_RGBA32);
    if (s == nullptr) throw std::runtime_error("创建纯色表面失败");
    SDL_FillSurfaceRect(s, nullptr, SDL_MapSurfaceRGBA(s, c.r, c.g, c.b, c.a));
    solidSurfaces[key] = s;
    return s;
}

SDL_Surface* TetrisApplication::Impl::loadUiImage(const std::string& key, const std::string& fileName) {
    const auto it = uiImages.find(key);
    if (it != uiImages.end()) return it->second;
    const std::string path = "assets/texture/tetris/" + fileName;
    SDL_Surface* raw = IMG_Load(path.c_str());
    if (raw == nullptr) throw std::runtime_error("图片加载失败 " + path + "：" + SDL_GetError());

    // 结算/胜负图原图达 1580x986（约 6MB+ 像素），若直接作为 surface 交给 Render2DPass，
    // 即使隐藏每帧也会被逐字节 hashSurface 检测改动而拖慢帧率。这里在加载时一次性缩放到显示尺寸，
    // 绘制 1:1 贴图更清晰，也避免每帧对大像素缓冲做哈希。
    int targetW = raw->w, targetH = raw->h;
    if (key == "over" || key == "win" || key == "lose") { targetW = 640; targetH = 544; }
    else if (key == "logo") { targetW = 320; targetH = 288; }
    else if (key == "pause" || key == "continue") { targetW = 28; targetH = 28; }

    SDL_Surface* s = raw;
    if (raw->w != targetW || raw->h != targetH) {
        s = SDL_ScaleSurface(raw, targetW, targetH, SDL_SCALEMODE_LINEAR);
        SDL_DestroySurface(raw);
        if (s == nullptr) throw std::runtime_error("缩放 UI 图片失败 " + path);
    }
    uiImages[key] = s;
    return s;
}

Entity TetrisApplication::Impl::makeRect(ecs::Scene* s, float left, float top, float w, float h,
                                        SDL_Color color, int zOrder, bool visible) {
    SDL_Surface* surf = solidSurface(color);
    const Entity e = ecs::createEntity(s);
    ecs::setComponent<ecs::Enabled>(s, e, ecs::Enabled{visible});
    ecs::setComponent<Transform2DComp>(s, e, Transform2DComp{
        Transform2D{centerForRect(left, top, w, h), 0.0f, glm::vec2(w, h)}, nullptr});
    Material material;
    material.passRecipeMap["2dprocess"] = SoftRecipe{"2dprocess", C(255, 255, 255), surf};
    ecs::setComponent<Drawable2DFlag>(s, e, Drawable2DFlag{zOrder, material, Mesh{}});
    return track(s, e);
}

Entity TetrisApplication::Impl::makeImage(ecs::Scene* s, SDL_Surface* img, float left, float top,
                                         float targetW, float targetH, int zOrder, bool visible) {
    if (img == nullptr) throw std::runtime_error("makeImage 收到空图片指针");
    const Entity e = ecs::createEntity(s);
    ecs::setComponent<ecs::Enabled>(s, e, ecs::Enabled{visible});
    ecs::setComponent<Transform2DComp>(s, e, Transform2DComp{
        Transform2D{centerForRect(left, top, targetW, targetH), 0.0f,
                    glm::vec2(targetW / img->w, targetH / img->h)}, nullptr});
    Material material;
    material.passRecipeMap["2dprocess"] = SoftRecipe{"2dprocess", C(255, 255, 255), img};
    ecs::setComponent<Drawable2DFlag>(s, e, Drawable2DFlag{zOrder, material, Mesh{}});
    return track(s, e);
}

Entity TetrisApplication::Impl::makeLabel(ecs::Scene* s, const std::string& text, float centerPxX,
                                         float centerPxY, int fontSize, SDL_Color color, int zOrder, bool visible) {
    const Entity e = ecs::createEntity(s);
    ecs::setComponent<ecs::Enabled>(s, e, ecs::Enabled{visible});
    ecs::setComponent<Transform2DComp>(s, e, Transform2DComp{
        Transform2D{centerForPoint(centerPxX, centerPxY), 0.0f, glm::vec2(1.0f, 1.0f)}, nullptr});
    ecs::setComponent<TextLabelComp>(s, e, TextLabelComp{text, FONT_PATH, fontSize, color, zOrder});
    return track(s, e);
}

void TetrisApplication::Impl::setEnabled(ecs::Scene* s, Entity e, bool enabled) {
    if (!ecs::isEntityAlive(s, e)) return;
    if (auto* comp = ecs::getComponentPtr<ecs::Enabled>(s, e)) {
        if (comp->value != enabled) comp->value = enabled;
    } else {
        ecs::setComponent<ecs::Enabled>(s, e, ecs::Enabled{enabled});
    }
}

void TetrisApplication::Impl::setRectColor(ecs::Scene* s, Entity e, SDL_Color color) {
    if (!ecs::isEntityAlive(s, e)) return;
    if (auto* drawable = ecs::getComponentPtr<Drawable2DFlag>(s, e)) {
        const auto it = drawable->material.passRecipeMap.find("2dprocess");
        if (it != drawable->material.passRecipeMap.end()) {
            if (auto* recipe = std::any_cast<SoftRecipe>(&it->second)) recipe->surface = solidSurface(color);
        }
    }
}

void TetrisApplication::Impl::setImageSurface(ecs::Scene* s, Entity e, SDL_Surface* img, float targetW, float targetH) {
    if (!ecs::isEntityAlive(s, e) || img == nullptr) return;
    if (auto* drawable = ecs::getComponentPtr<Drawable2DFlag>(s, e)) {
        if (auto it = drawable->material.passRecipeMap.find("2dprocess"); it != drawable->material.passRecipeMap.end()) {
            if (auto* recipe = std::any_cast<SoftRecipe>(&it->second)) recipe->surface = img;
        }
    }
    if (auto* tc = ecs::getComponentPtr<Transform2DComp>(s, e)) {
        tc->transform.scale = glm::vec2(targetW / img->w, targetH / img->h);
    }
}

void TetrisApplication::Impl::setLabelText(ecs::Scene* s, Entity e, const std::string& text) {
    if (!ecs::isEntityAlive(s, e)) return;
    if (auto* label = ecs::getComponentPtr<TextLabelComp>(s, e)) {
        if (label->text != text) label->text = text;
    }
}

void TetrisApplication::Impl::setLabelColor(ecs::Scene* s, Entity e, SDL_Color color) {
    if (!ecs::isEntityAlive(s, e)) return;
    if (auto* label = ecs::getComponentPtr<TextLabelComp>(s, e)) {
        if (!sameColor(label->color, color)) label->color = color;
    }
}

void TetrisApplication::Impl::setLabelPosition(ecs::Scene* s, Entity e, float centerPxX, float centerPxY) {
    if (!ecs::isEntityAlive(s, e)) return;
    if (auto* tc = ecs::getComponentPtr<Transform2DComp>(s, e)) {
        tc->transform.position = centerForPoint(centerPxX, centerPxY);
    }
}

void TetrisApplication::Impl::setEntitiesVisible(ecs::Scene* s, const std::vector<Entity>& list, bool visible) {
    for (Entity e : list) setEnabled(s, e, visible);
}

void TetrisApplication::Impl::getMousePixel(float& mx, float& my) const {
    float x = 0.0f, y = 0.0f;
    SDL_GetMouseState(&x, &y);
    mx = x;
    my = y;
}

bool TetrisApplication::Impl::keyDownThisFrame(SDL_Scancode sc) const {
    return std::find(keyDownEvents.begin(), keyDownEvents.end(), sc) != keyDownEvents.end();
}

// ================= 动态棋盘方块与动画插件插值 =================

void TetrisApplication::Impl::BoardView::destroyDynamic(ecs::Scene* s) {
    for (auto& v : fixedViews) {
        if (v.entity != 0 && ecs::isEntityAlive(s, v.entity)) ecs::destroyEntity(s, v.entity);
    }
    fixedViews.clear();
    for (int slot = 0; slot < 2; ++slot) {
        if (activeAlive[slot]) {
            for (Entity e : activeEntities[slot]) {
                if (ecs::isEntityAlive(s, e)) ecs::destroyEntity(s, e);
            }
        }
        activeAlive[slot] = false;
        activeColor[slot] = -1;
        activeArmed[slot] = false;
    }
}

Entity TetrisApplication::Impl::spawnBlockEntity(ecs::Scene* s, const BoardView& bv, int row, int col, int color, bool useWhite) {
    SDL_Surface* surf = useWhite ? whiteSurface : blockSurfaces[color % 5];
    if (surf == nullptr) throw std::runtime_error("方块贴图 surface 为空");
    const Entity e = ecs::createEntity(s);
    ecs::setComponent<ecs::Enabled>(s, e, ecs::Enabled{true});
    ecs::setComponent<Transform2DComp>(s, e, Transform2DComp{
        Transform2D{worldForCell(bv, row, col), 0.0f, glm::vec2(BLOCK_PX / surf->w, BLOCK_PX / surf->h)}, nullptr});
    Material material;
    material.passRecipeMap["2dprocess"] = SoftRecipe{"2dprocess", C(255, 255, 255), surf};
    ecs::setComponent<Drawable2DFlag>(s, e, Drawable2DFlag{2, material, Mesh{}});
    return e;
}

void TetrisApplication::Impl::syncBoardView(ecs::Scene* s, BoardView& bv,
                                           const tetris::TetrisCore& core, double dtMs) {
    using tetris::COLS;
    // 1) 若本帧发生了压实移动（FixedBoard::dodelete 记录 lastMoves），按旧位置认领已有精灵，避免销毁重建闪烁。
    const auto& moves = core.fixed().lastMoves();
    if (!moves.empty()) {
        std::map<int, int> oldToNew;
        for (const auto& m : moves) oldToNew[m.fromRow * COLS + m.col] = m.toRow * COLS + m.col;

        std::vector<FixedView> survivors;
        survivors.reserve(bv.fixedViews.size());
        for (const FixedView& v : bv.fixedViews) {
            const int oldKey = v.row * COLS + v.col;
            const int newKey = oldToNew.count(oldKey) ? oldToNew[oldKey] : oldKey;
            const int nr = newKey / COLS, nc = newKey % COLS;
            if (core.at(nr, nc) == tetris::EMPTY_CELL) {
                if (ecs::isEntityAlive(s, v.entity)) ecs::destroyEntity(s, v.entity); // 闪烁完毕移除的格子立即销毁
                continue;
            }
            FixedView nv = v;
            nv.row = nr;
            nv.col = nc;
            nv.color = core.at(nr, nc);
            survivors.push_back(nv);

            if (oldKey != newKey) {
                // 纯数据 TweenComp（无闭包）：压实后下落方块按 easeOutCubic 先快后慢滑到目标行
                const float fromY = worldForCell(bv, v.row, v.col).y;
                const float toY = worldForCell(bv, nr, nc).y;
                TweenTrack tr;
                tr.property = TweenProperty::PosY;
                tr.easing = TweenEasing::EaseOutCubic;
                tr.from = fromY;
                tr.to = toY;
                tr.duration = static_cast<float>(COMPACT_SLIDE_SECONDS);
                tr.loop = false;
                TweenComp tw{{tr}, true};
                // 若落地缩放补间尚未播完，保留其 ScaleX/ScaleY 轨道，避免 scale 停在放大值
                if (const auto* prev = ecs::getComponentPtr<TweenComp>(s, v.entity)) {
                    for (const auto& oldTr : prev->tracks) {
                        if (!oldTr.finished && (oldTr.property == TweenProperty::ScaleX ||
                                                oldTr.property == TweenProperty::ScaleY)) {
                            tw.tracks.push_back(oldTr);
                        }
                    }
                }
                ecs::setComponent<TweenComp>(s, v.entity, std::move(tw));
                if (auto* tc = ecs::getComponentPtr<Transform2DComp>(s, v.entity)) {
                    tc->transform.position.y = fromY; // 从旧行位置起步滑动
                }
            }
        }
        bv.fixedViews = std::move(survivors);
    }

    // 2) 通用对账：移除已不在固定棋盘上的视图，为新增固定格创建视图（立即创建/销毁，无隐藏池）。
    for (size_t i = bv.fixedViews.size(); i-- > 0;) {
        const FixedView& v = bv.fixedViews[i];
        if (core.at(v.row, v.col) == tetris::EMPTY_CELL) {
            if (ecs::isEntityAlive(s, v.entity)) ecs::destroyEntity(s, v.entity);
            bv.fixedViews.erase(bv.fixedViews.begin() + static_cast<long long>(i));
        }
    }
    for (int r = 0; r < tetris::ROWS; ++r) {
        for (int c = 0; c < COLS; ++c) {
            const int color = core.at(r, c);
            if (color == tetris::EMPTY_CELL) continue;
            bool found = false;
            for (const auto& v : bv.fixedViews) {
                if (v.row == r && v.col == c) { found = true; break; }
            }
            if (!found) {
                Entity e = spawnBlockEntity(s, bv, r, c, color, false);
                // 落块落地缩放补间（纯数据 TweenComp，作用于 ScaleX/ScaleY，不与 PosY 滑落冲突）
                const SDL_Surface* surf = blockSurfaces[color % 5];
                const float baseSX = BLOCK_PX / static_cast<float>(surf->w);
                const float baseSY = BLOCK_PX / static_cast<float>(surf->h);
                TweenTrack sx;
                sx.property = TweenProperty::ScaleX;
                sx.easing = TweenEasing::EaseOutQuad;
                sx.from = baseSX * 1.28f; sx.to = baseSX; sx.duration = 0.15f;
                TweenTrack sy = sx;
                sy.property = TweenProperty::ScaleY;
                sy.from = baseSY * 1.28f; sy.to = baseSY;
                ecs::setComponent<TweenComp>(s, e, TweenComp{{sx, sy}, true});
                if (auto* tc = ecs::getComponentPtr<Transform2DComp>(s, e)) {
                    tc->transform.scale = glm::vec2(sx.from, sy.from);
                }
                bv.fixedViews.push_back(FixedView{r, c, color, e});
            }
        }
    }

    // 固定格位置与闪烁显隐：正在做 PosY 压实补间的格子只同步 X，Y 交给 TweenSystem 写入（避免互相覆盖）
    for (const auto& v : bv.fixedViews) {
        if (auto* tc = ecs::getComponentPtr<Transform2DComp>(s, v.entity)) {
            const glm::vec2 target = worldForCell(bv, v.row, v.col);
            tc->transform.position.x = target.x;
            bool posYTweenActive = false;
            if (const auto* tw = ecs::getComponentPtr<TweenComp>(s, v.entity)) {
                for (const auto& tr : tw->tracks) {
                    if (tr.property == TweenProperty::PosY && !tr.finished) {
                        posYTweenActive = true;
                        break;
                    }
                }
            }
            if (!posYTweenActive) tc->transform.position.y = target.y;
        }
        setEnabled(s, v.entity, core.isCellVisible(v.row, v.col));
    }

    // 活动块（每个槽独立：颜色或技能附魔变化时重建 4 实体，否则只更新坐标；附魔用白贴图）
    for (int slot = 0; slot < core.playerCount(); ++slot) {
        if (!core.hasActivePiece(slot)) {
            if (bv.activeAlive[slot]) {
                for (Entity e : bv.activeEntities[slot]) {
                    if (ecs::isEntityAlive(s, e)) ecs::destroyEntity(s, e);
                }
                bv.activeAlive[slot] = false;
                bv.activeColor[slot] = -1;
                bv.activeArmed[slot] = false;
            }
            continue;
        }
        const bool armed = core.slotSkillArmed(slot);
        const int color = core.activeColor(slot);
        const auto cells = core.activeCells(slot);
        if (!bv.activeAlive[slot] || bv.activeColor[slot] != color || bv.activeArmed[slot] != armed) {
            if (bv.activeAlive[slot]) {
                for (Entity e : bv.activeEntities[slot]) {
                    if (ecs::isEntityAlive(s, e)) ecs::destroyEntity(s, e);
                }
            }
            for (int i = 0; i < 4; ++i) {
                bv.activeEntities[slot][i] = spawnBlockEntity(
                    s, bv, cells[i].row, cells[i].col, color, armed);
            }
            bv.activeAlive[slot] = true;
            bv.activeColor[slot] = color;
            bv.activeArmed[slot] = armed;
        } else {
            for (int i = 0; i < 4; ++i) {
                if (auto* tc = ecs::getComponentPtr<Transform2DComp>(s, bv.activeEntities[slot][i])) {
                    tc->transform.position = worldForCell(bv, cells[i].row, cells[i].col);
                }
            }
        }
    }

    // 压实 PosY 与落地 Scale 补间统一由 Impl::update 中的 tweenSystem 每帧推进一次（支持对战双棋盘）。
}

// ================= 屏幕切换与菜单/设置/帮助实现 =================

void TetrisApplication::Impl::switchScreen(const std::string& sceneName, float w, float h, const std::string& caption) {
    ecs::Scene* s = ensureScene(sceneName, w, h);
    screenW = w;
    screenH = h;
    if (auto* tc = ecs::getComponentPtr<Camera2DComp>(s, sceneCameras[sceneName])) {
        tc->captureWidth = w;
        tc->captureHeight = h;
    }
    int curW = 0, curH = 0;
    SDL_GetWindowSize(window, &curW, &curH);
    if (curW != static_cast<int>(w) || curH != static_cast<int>(h)) {
        SDL_SetWindowSize(window, static_cast<int>(w), static_cast<int>(h));
    }
    SDL_SetWindowTitle(window, caption.c_str());
    sceneManager.switchTo(sceneName);
    currentScreen = sceneName;
}

void TetrisApplication::Impl::enterLogo() {
    switchScreen("logo", 640.0f, 576.0f, "俄罗斯方块");
    ecs::Scene* s = scenes["logo"].get();
    clearTracked(s);
    makeLabel(s, "制作人：liuyi", 320.0f, 144.0f, 48, C(255, 255, 255), 20);
    makeImage(s, loadUiImage("logo", "logo.png"), 160.0f, 240.0f, 320.0f, 288.0f, 4);
    makeLabel(s, "按任意键或点击跳过", 320.0f, 556.0f, 18, C(180, 180, 180), 20);
    logoElapsedMs = 0.0;
}

void TetrisApplication::Impl::enterMenuStage(MenuStage stage) {
    menuStage = stage;
    std::string title;
    std::vector<std::string> options;
    switch (stage) {
        case MenuStage::MainMenu:
            title = "主菜单"; options = {"开始游戏", "设置", "帮助"}; break;
        case MenuStage::Players:
            title = "选择游戏模式"; options = {"单人模式", "双人模式"}; break;
        case MenuStage::Relation:
            title = "选择游戏方式"; options = {"限时对战", "合作协同"}; break;
        case MenuStage::Skill:
            title = "选择游戏玩法"; options = {"无技能模式", "即时技能模式", "存储技能模式"}; break;
    }
    switchScreen("menu", 640.0f, 576.0f, title);
    ecs::Scene* s = scenes["menu"].get();
    clearTracked(s);
    menuButtons.clear();
    makeLabel(s, title, 320.0f, 38.0f, 30, C(255, 255, 255), 20);
    for (size_t i = 0; i < options.size(); ++i) {
        ButtonWidgets b;
        b.build(*this, s, options[i], (640.0f - 240.0f) * 0.5f, 86.0f + static_cast<float>(i) * 90.0f,
                240.0f, 64.0f, 26);
        menuButtons.push_back(b);
    }
    const bool allowBack = (stage != MenuStage::MainMenu);
    if (allowBack) {
        backButton.build(*this, s, "返回", (640.0f - 150.0f) * 0.5f, 576.0f - 86.0f, 150.0f, 46.0f, 22);
    }
    makeLabel(s, allowBack ? "Esc：返回上一级" : "Esc：退出游戏",
              320.0f, 576.0f - 22.0f, 16, C(170, 170, 170), 20);
}

void TetrisApplication::Impl::updateMenu() {
    ecs::Scene* s = scenes["menu"].get();
    const bool allowBack = (menuStage != MenuStage::MainMenu);
    for (auto& b : menuButtons) b.sync(*this, s, false, true);
    if (allowBack) backButton.sync(*this, s, false, true);

    for (size_t i = 0; i < menuButtons.size(); ++i) {
        if (menuButtons[i].clicked()) {
            selectMenuChoice(static_cast<int>(i));
            return;
        }
    }
    if (allowBack && backButton.clicked()) {
        backFromMenu();
        return;
    }
    for (SDL_Scancode sc : keyDownEvents) {
        if (sc == SDL_SCANCODE_ESCAPE) {
            backFromMenu();
            return;
        }
    }
}

void TetrisApplication::Impl::selectMenuChoice(int choice) {
    switch (menuStage) {
        case MenuStage::MainMenu:
            if (choice == 0) enterMenuStage(MenuStage::Players);
            else if (choice == 1) enterSettings();
            else if (choice == 2) enterHelp();
            break;
        case MenuStage::Players:
            flowPlayers = choice + 1;
            flowRelation = -1;
            if (flowPlayers == 2) enterMenuStage(MenuStage::Relation);
            else enterMenuStage(MenuStage::Skill);
            break;
        case MenuStage::Relation:
            flowRelation = choice;
            if (choice == 0) enterTimeInput();
            else enterMenuStage(MenuStage::Skill);
            break;
        case MenuStage::Skill:
            flowSkillMode = static_cast<SkillMode>(choice);
            if (flowPlayers == 2 && flowRelation == 0) enterBattleSession(flowSkillMode, flowKeeptime);
            else enterSingleSession(flowPlayers, flowSkillMode);
            break;
    }
}

void TetrisApplication::Impl::backFromMenu() {
    switch (menuStage) {
        case MenuStage::MainMenu:
            quitFlag = true; // 与修后版主菜单 Esc 退出程序一致
            break;
        case MenuStage::Players:
            enterMenuStage(MenuStage::MainMenu); // play_flow 返回主菜单循环
            break;
        case MenuStage::Relation:
            enterMenuStage(MenuStage::Players);
            break;
        case MenuStage::Skill:
            if (flowPlayers == 2 && flowRelation == 0) enterTimeInput();
            else if (flowPlayers == 2) enterMenuStage(MenuStage::Relation);
            else enterMenuStage(MenuStage::Players);
            break;
    }
}

void TetrisApplication::Impl::enterTimeInput() {
    switchScreen("time", 640.0f, 576.0f, "自定义时限");
    ecs::Scene* s = scenes["time"].get();
    clearTracked(s);
    timeBoxText.clear(); // InputBox("") 每次重新进入都是空文本（与修后版一致）
    timeBoxFocused = true;
    timeTip.clear();

    makeLabel(s, "输入对战时间(s)", 320.0f, 118.0f, 28, C(255, 255, 255), 20);
    timeInputBorder = makeRect(s, 200.0f - 5.0f, 195.0f, 250.0f, 74.0f, C(0, 140, 0), 5);
    timeInputFill = makeRect(s, 200.0f, 200.0f, 240.0f, 64.0f, C(255, 255, 0), 6);
    timeInputLabel = makeLabel(s, "", 320.0f, 232.0f, 30, C(0, 0, 0), 22);

    timeStartBtn.build(*this, s, "开始游戏", 235.0f, 300.0f, 170.0f, 60.0f, 25);
    timeBackBtn.build(*this, s, "返回", 245.0f, 382.0f, 150.0f, 46.0f, 22);
    timeTipLabel = makeLabel(s, "", 320.0f, 468.0f, 22, C(255, 110, 110), 20, false);
}

void TetrisApplication::Impl::updateTimeInput() {
    ecs::Scene* s = scenes["time"].get();

    auto trySubmit = [&]() -> bool {
        bool digitsOk = !timeBoxText.empty();
        for (char ch : timeBoxText) {
            if (ch < '0' || ch > '9') digitsOk = false;
        }
        if (digitsOk) {
            const long value = std::strtol(timeBoxText.c_str(), nullptr, 10);
            if (value >= 1 && value <= 99999) {
                flowKeeptime = static_cast<int>(value);
                enterMenuStage(MenuStage::Skill);
                return true;
            }
        }
        timeTip = "请输入 1～99999 的整数秒！";
        return false;
    };

    for (SDL_Scancode sc : keyDownEvents) {
        if (sc == SDL_SCANCODE_ESCAPE) {
            enterMenuStage(MenuStage::Relation);
            return;
        }
        const bool shiftHeld = InputState::isDown(SDL_SCANCODE_LSHIFT) || InputState::isDown(SDL_SCANCODE_RSHIFT);
        if (!shiftHeld && sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_9) {
            if (timeBoxText.size() < 5) timeBoxText.push_back(static_cast<char>('1' + (sc - SDL_SCANCODE_1)));
        } else if (!shiftHeld && sc == SDL_SCANCODE_0) {
            if (timeBoxText.size() < 5) timeBoxText.push_back('0');
        } else if (!shiftHeld && sc >= SDL_SCANCODE_KP_1 && sc <= SDL_SCANCODE_KP_9) {
            if (timeBoxText.size() < 5) timeBoxText.push_back(static_cast<char>('1' + (sc - SDL_SCANCODE_KP_1)));
        } else if (!shiftHeld && sc == SDL_SCANCODE_KP_0) {
            if (timeBoxText.size() < 5) timeBoxText.push_back('0');
        } else if (sc == SDL_SCANCODE_BACKSPACE) {
            if (!timeBoxText.empty()) timeBoxText.pop_back();
        } else if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) {
            if (trySubmit()) return;
        }
    }

    if (timeStartBtn.clicked()) {
        if (trySubmit()) return;
    } else if (timeBackBtn.clicked()) {
        enterMenuStage(MenuStage::Relation);
        return;
    } else {
        for (const auto& pos : mouseClicks) {
            timeBoxFocused = (pos.x >= 195.0f && pos.x <= 445.0f && pos.y >= 195.0f && pos.y <= 269.0f);
        }
    }

    timeStartBtn.sync(*this, s, false, true);
    timeBackBtn.sync(*this, s, false, true);
    setRectColor(s, timeInputFill, timeBoxFocused ? C(255, 255, 0) : C(255, 255, 200));
    setLabelText(s, timeInputLabel, timeBoxText);
    setLabelText(s, timeTipLabel, timeTip);
    setEnabled(s, timeTipLabel, !timeTip.empty());
}

void TetrisApplication::Impl::enterSettings() {
    switchScreen("settings", 640.0f, 576.0f, "设置");
    ecs::Scene* s = scenes["settings"].get();
    clearTracked(s);

    settingNames = tetris::loadBindingNames(DATA_PATH);
    listenIdx = -1;
    settingTip = "点击按钮后按新键即可更改；改键会自动保存";

    makeRect(s, 0.0f, 0.0f, 640.0f, 576.0f, C(16, 22, 34), 0);
    makeRect(s, 8.0f, 200.0f, 624.0f, 285.0f, C(24, 32, 48), 1);
    makeLabel(s, "键位设置", 320.0f, 34.0f, 30, C(255, 255, 255), 20);
    settingTipLabel = makeLabel(s, settingTip, 320.0f, 86.0f, 18, C(255, 235, 140), 20);

    const char* colLabels[5] = {"技能", "左移", "右移", "旋转", "软降"};
    const float colX[5] = {122.0f, 224.0f, 326.0f, 428.0f, 530.0f};
    const float rowY[3] = {248.0f, 332.0f, 416.0f};
    const char* rowLabels[3] = {"单人键位", "合作 P1", "合作 P2"};

    for (int col = 0; col < 5; ++col) {
        makeLabel(s, colLabels[col], colX[col] + 45.0f, 218.0f, 20, C(255, 255, 255), 20);
    }
    for (int row = 0; row < 3; ++row) {
        const std::string label = rowLabels[row];
        makeLabel(s, label, 14.0f + approxTextWidth(label, 20) * 0.5f, rowY[row] + 24.0f, 20, C(255, 255, 255), 20);
    }
    for (int i = 0; i < tetris::BINDING_COUNT; ++i) {
        const int row = i / 5, col = i % 5;
        settingBtns[i].build(*this, s, tetris::displayKeyName(settingNames[i]),
                             colX[col], rowY[row], 90.0f, 48.0f, 20);
    }
    settingReturnBtn.build(*this, s, "返回", 640.0f - 112.0f, 24.0f, 92.0f, 42.0f, 22);
    makeRect(s, 0.0f, 576.0f - 44.0f, 640.0f, 44.0f, C(11, 16, 25), 3);
    makeLabel(s, "单人键组与合作键组内不允许重键；单人 Space 与合作 Space 可共存",
              320.0f, 576.0f - 22.0f, 17, C(255, 255, 255), 23);
}

void TetrisApplication::Impl::updateSettings() {
    ecs::Scene* s = scenes["settings"].get();
    const char* rowLabels[3] = {"单人键位", "合作 P1", "合作 P2"};
    const char* colLabels[5] = {"技能", "左移", "右移", "旋转", "软降"};
    auto actionName = [&](int idx) -> std::string {
        return std::string(rowLabels[idx / 5]) + "的" + colLabels[idx % 5];
    };

    for (SDL_Scancode sc : keyDownEvents) {
        if (listenIdx >= 0) {
            if (sc == SDL_SCANCODE_ESCAPE) {
                listenIdx = -1;
                settingTip = "已取消本次改键（Esc 未绑定）";
                continue;
            }
            const std::string candidate = scancodeToBindingName(sc);
            if (candidate == "unknown") continue;
            auto trial = settingNames;
            trial[listenIdx] = candidate;
            const int conflict = tetris::findBindingConflict(trial, listenIdx);
            if (conflict >= 0) {
                settingTip = "冲突：" + actionName(conflict) + " 已使用该键，请换键或 Esc 取消";
                continue;
            }
            settingNames[listenIdx] = candidate;
            try {
                tetris::saveBindingNames(settingNames, DATA_PATH);
                settingTip = "已保存：" + actionName(listenIdx) + " = " + tetris::displayKeyName(candidate);
            } catch (const std::exception& e) {
                settingTip = std::string("保存键位失败：") + e.what();
            }
            listenIdx = -1;
        } else if (sc == SDL_SCANCODE_ESCAPE) {
            enterMenuStage(MenuStage::MainMenu);
            return;
        }
    }

    if (settingReturnBtn.clicked()) {
        enterMenuStage(MenuStage::MainMenu);
        return;
    }
    for (int i = 0; i < tetris::BINDING_COUNT; ++i) {
        if (settingBtns[i].clicked()) {
            listenIdx = i;
            settingTip = "请按下「" + actionName(i) + "」的新按键（Esc 取消）";
            break;
        }
    }

    for (int i = 0; i < tetris::BINDING_COUNT; ++i) {
        settingBtns[i].sync(*this, s, i == listenIdx, true, tetris::displayKeyName(settingNames[i]));
    }
    settingReturnBtn.sync(*this, s, false, true);
    setLabelText(s, settingTipLabel, settingTip);
}

void TetrisApplication::Impl::enterHelp() {
    switchScreen("help", 640.0f, 576.0f, "帮助");
    ecs::Scene* s = scenes["help"].get();
    clearTracked(s);
    makeRect(s, 0.0f, 0.0f, 640.0f, 576.0f, C(12, 18, 28), 0);
    makeLabel(s, "技能与操作说明", 320.0f, 30.0f, 28, C(255, 255, 255), 20);

    struct HelpLine { const char* text; int size; SDL_Color color; };
    const HelpLine lines[9] = {
        {"方形：清除落点外扩 3 格区域", 20, C(255, 255, 255)},
        {"长条：清除最下方 3 层", 20, C(255, 255, 255)},
        {"Z / S：右下斜劈 / 左下斜劈", 20, C(255, 255, 255)},
        {"L / J：按旋转方向铲向一侧", 20, C(255, 255, 255)},
        {"T：以落点中心竖劈 5 列", 20, C(255, 255, 255)},
        {"只有自然满行得分（每行 1 分），技能消除不计分。", 18, C(255, 235, 140)},
        {"存储技能：消行攒技能点，按技能键给当前块挂技能（按一次算一次）。", 17, C(210, 230, 255)},
        {"单人支持方向键或 WASD；合作 P1：WASD+空格，P2：方向键+Enter。", 17, C(210, 230, 255)},
        {"游戏中 Esc 或顶部按钮暂停；结束后 R 重开、Esc 返回主菜单。", 17, C(210, 230, 255)},
    };
    for (int i = 0; i < 9; ++i) {
        makeLabel(s, lines[i].text, 320.0f, 82.0f + static_cast<float>(i) * 44.0f,
                  lines[i].size, lines[i].color, 20);
    }
    helpReturnBtn.build(*this, s, "返回", (640.0f - 130.0f) * 0.5f, 576.0f - 64.0f, 130.0f, 44.0f, 22);
}

void TetrisApplication::Impl::updateHelp() {
    ecs::Scene* s = scenes["help"].get();
    helpReturnBtn.sync(*this, s, false, true);
    for (SDL_Scancode sc : keyDownEvents) {
        if (sc == SDL_SCANCODE_ESCAPE) {
            enterMenuStage(MenuStage::MainMenu);
            return;
        }
    }
    if (helpReturnBtn.clicked()) {
        enterMenuStage(MenuStage::MainMenu);
        return;
    }
}

// ================= 会话配置与游戏会话实现 =================

tetris::BoardConfig TetrisApplication::Impl::makeBoardConfigForSingle(
    int playerCount, SkillMode mode, uint32_t seed) const {
    const auto names = tetris::loadBindingNames(DATA_PATH);
    std::array<int, 5> k0{}, k1{};
    if (playerCount == 1) {
        for (int i = 0; i < 5; ++i) k0[i] = static_cast<int>(bindingNameToScancode(names[i]));
        for (int i = 0; i < 5; ++i) k1[i] = -1;
    } else {
        for (int i = 0; i < 5; ++i) k0[i] = static_cast<int>(bindingNameToScancode(names[5 + i]));
        for (int i = 0; i < 5; ++i) k1[i] = static_cast<int>(bindingNameToScancode(names[10 + i]));
    }
    return makeBoardConfigForSingleKeys(k0, k1, playerCount, mode, seed, playerCount == 1);
}

tetris::BoardConfig TetrisApplication::Impl::makeBoardConfigForSingleKeys(
    const std::array<int, 5>& k0, const std::array<int, 5>& k1,
    int playerCount, SkillMode mode, uint32_t seed, bool fallback) const {
    tetris::BoardConfig cfg;
    cfg.playerCount = playerCount;
    cfg.mode = mode;
    cfg.keys0 = k0;
    cfg.keys1 = k1;
    cfg.allowInputFallback = fallback && playerCount == 1;
    cfg.fallbackArrowKeys = {SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_UP, SDL_SCANCODE_DOWN};
    cfg.fallbackWasdKeys = {SDL_SCANCODE_A, SDL_SCANCODE_D, SDL_SCANCODE_W, SDL_SCANCODE_S};
    cfg.seed = seed;
    return cfg;
}

tetris::KeyInputState TetrisApplication::Impl::collectKeyInput() const {
    tetris::KeyInputState in;
    const int maxSc = std::min(static_cast<int>(SDL_SCANCODE_COUNT), tetris::KEY_CAPACITY);
    for (int sc = 0; sc < maxSc; ++sc) {
        if (InputState::isDown(static_cast<SDL_Scancode>(sc))) in.held.set(sc);
        if (InputState::isPressed(static_cast<SDL_Scancode>(sc))) in.pressed.set(sc);
    }
    return in;
}

// 在场景内预创建一块棋盘的静态装饰（底色、细网格线、外框），加入调用方列表便于管理。
void TetrisApplication::Impl::buildDecorRects(ecs::Scene* s, float leftPx, float topPx,
                                              SDL_Color bgColor, std::vector<Entity>& outList) {
    outList.push_back(makeRect(s, leftPx, topPx, 640.0f, 544.0f, bgColor, 0));
    const SDL_Color gridColor = C(18, 40, 52);
    for (int col = 1; col < tetris::COLS; ++col) {
        outList.push_back(makeRect(s, leftPx + col * 32.0f, topPx, 1.0f, 544.0f, gridColor, 1));
    }
    for (int row = 1; row < tetris::ROWS; ++row) {
        outList.push_back(makeRect(s, leftPx, topPx + row * 32.0f, 640.0f, 1.0f, gridColor, 1));
    }
    const SDL_Color borderColor = C(70, 120, 130);
    outList.push_back(makeRect(s, leftPx, topPx, 640.0f, 2.0f, borderColor, 4));
    outList.push_back(makeRect(s, leftPx, topPx + 542.0f, 640.0f, 2.0f, borderColor, 4));
    outList.push_back(makeRect(s, leftPx, topPx, 2.0f, 544.0f, borderColor, 4));
    outList.push_back(makeRect(s, leftPx + 638.0f, topPx, 2.0f, 544.0f, borderColor, 4));
}

void TetrisApplication::Impl::enterSingleSession(int playerCount, SkillMode mode) {
    const std::string caption = (playerCount == 1)
        ? "俄罗斯方块 - 单人：方向键或WASD，Esc暂停"
        : "俄罗斯方块 - 合作 P1:WASD+空格 P2:方向键+Enter";

    // 创建新规则核心与计时器（每次新会话重新随机种子，对应 Python seed=None）
    auto cfg = makeBoardConfigForSingle(playerCount, mode, static_cast<uint32_t>(randomSeed()));
    SingleSession session;
    session.core = std::make_unique<tetris::TetrisCore>(cfg);
    session.clock.startrecord();
    session.paused = false;
    session.pauseIconLook = true;
    single = std::move(session);

    switchScreen("game", 640.0f, 576.0f, caption);
    ecs::Scene* s = scenes["game"].get();
    single->boardView.destroyDynamic(s);
    clearTracked(s);
    single->decorEntities.clear();
    single->hintEntities.clear();

    rebuildSingleSessionWidgets(caption);
}

void TetrisApplication::Impl::rebuildSingleSessionWidgets(const std::string& caption) {
    (void)caption;
    ecs::Scene* s = scenes["game"].get();
    auto& sess = *single;

    buildDecorRects(s, 0.0f, 32.0f, C(0, 100, 100), sess.decorEntities);
    sess.topBar = makeRect(s, 0.0f, 0.0f, 640.0f, 32.0f, C(0, 0, 150), 1);

    sess.scoreLabel = makeLabel(s, "", 46.0f, 17.0f, 20, C(255, 255, 255), 20);
    sess.skillLabel = makeLabel(s, "", 136.0f, 17.0f, 20, C(255, 255, 210), 20, false);

    const float pauseX = 640.0f / 3.0f; // 213
    sess.pauseBorder = makeRect(s, pauseX, 0.0f, 32.0f, 32.0f, C(140, 255, 155), 5);
    sess.pauseImg = makeImage(s, loadUiImage("pause", "pause.jpeg"), pauseX + 2.0f, 2.0f, 28.0f, 28.0f, 6);
    sess.statusLabel = makeLabel(s, "暂停", pauseX + 64.0f, 16.0f, 20, C(255, 255, 255), 20);
    sess.timeLabel = makeLabel(s, "", 540.0f, 18.0f, 20, C(255, 255, 255), 20);

    // Toast 提示框（位置固定，尺寸随文本估算动态缩放）
    sess.toastBorder = makeRect(s, 0.0f, 0.0f, 100.0f, 38.0f, C(220, 190, 80), 8, false);
    sess.toastBox = makeRect(s, 0.0f, 0.0f, 98.0f, 36.0f, C(20, 26, 38), 9, false);
    sess.toastLabel = makeLabel(s, "", 320.0f, 222.0f, 20, C(255, 238, 140), 24, false);

    // 暂停半透明面板与文字
    sess.pausePanel = makeRect(s, 0.0f, 0.0f, 220.0f, 56.0f, C(0, 0, 0, 165), 10, false);
    if (auto* tc = ecs::getComponentPtr<Transform2DComp>(s, sess.pausePanel)) tc->transform.position = centerForPoint(320.0f, 304.0f);
    sess.pauseText = makeLabel(s, "已暂停", 320.0f, 304.0f, 28, C(255, 255, 255), 25, false);

    // 开局键位操作提示框（位置尺寸固定，只切 Enabled）
    const bool coop = sess.core->playerCount() == 2;
    const std::array<std::string, 3> hintLines = coop
        ? std::array<std::string, 3>{"P1：A/D 移动，W 旋转，S 软降，空格 技能",
                                     "P2：方向键移动/旋转/软降，Enter 技能",
                                     "Esc 暂停；按任意操作键后本提示消失"}
        : std::array<std::string, 3>{"方向键 或 WASD：左右移动，↑/W 旋转",
                                     "↓/S 软降；Space 在存储技能模式下使用技能",
                                     "Esc 或点击“暂停”文字暂停；按操作键后提示消失"};
    float maxW = 0.0f;
    for (const auto& line : hintLines) maxW = std::max(maxW, approxTextWidth(line, 18));
    const float boxW = maxW + 30.0f, boxH = 99.0f;
    const float boxLeft = 320.0f - boxW * 0.5f, boxTop = 328.0f - boxH * 0.5f;
    sess.hintEntities.push_back(makeRect(s, boxLeft - 1.0f, boxTop - 1.0f, boxW + 2.0f, boxH + 2.0f, C(90, 160, 190), 11, false));
    sess.hintEntities.push_back(makeRect(s, boxLeft, boxTop, boxW, boxH, C(18, 26, 40), 12, false));
    for (int i = 0; i < 3; ++i) {
        sess.hintEntities.push_back(makeLabel(s, hintLines[i], 320.0f, boxTop + 22.0f + i * 27.0f,
                                              18, C(240, 245, 255), 24, false));
    }

    // 游戏结束覆盖图、底部条与按钮（对应 _result_buttons）
    sess.overImage = makeImage(s, loadUiImage("over", "over.png"), 0.0f, 32.0f, 640.0f, 544.0f, 15, false);
    sess.resultBar = makeRect(s, 0.0f, 502.0f, 640.0f, 74.0f, C(18, 22, 32), 16, false);
    sess.resultLine = makeRect(s, 0.0f, 502.0f, 640.0f, 2.0f, C(220, 190, 70), 17, false);
    const float startX = (640.0f - 408.0f) * 0.5f; // 116
    sess.restartBtn.build(*this, s, "再来一局 (R)", startX, 520.0f, 180.0f, 44.0f, 20, false, 18);
    sess.menuBtn.build(*this, s, "返回主菜单 (Esc)", startX + 204.0f, 520.0f, 204.0f, 44.0f, 20, false, 18);
}

void TetrisApplication::Impl::updateSingleSession(double dtMs) {
    auto& sess = *single;
    ecs::Scene* s = scenes["game"].get();
    const float pauseX = 640.0f / 3.0f;

    auto togglePause = [&]() {
        if (sess.core->end() != 0) return;
        sess.paused = !sess.paused;
        sess.pauseIconLook = !sess.pauseIconLook;
        if (sess.paused) sess.clock.pauserecord();
        else sess.clock.continuerecord();
    };
    auto isRestartKey = [](SDL_Scancode sc) {
        return sc == SDL_SCANCODE_R || sc == SDL_SCANCODE_SPACE ||
               sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER;
    };

    if (sess.core->end() != 0) {
        bool doRestart = false, toMenu = false;
        for (SDL_Scancode sc : keyDownEvents) {
            if (isRestartKey(sc)) doRestart = true;
            else if (sc == SDL_SCANCODE_ESCAPE || sc == SDL_SCANCODE_M) toMenu = true;
        }
        if (sess.restartBtn.clicked()) doRestart = true;
        else if (sess.menuBtn.clicked()) toMenu = true;
        if (toMenu) { leaveSessionToMenu(); return; }
        if (doRestart) {
            enterSingleSession(sess.core->playerCount(), sess.core->skillMode());
            return;
        }
        sess.clock.stoprecord();
    } else {
        bool doToggle = false;
        for (SDL_Scancode sc : keyDownEvents) {
            if (sc == SDL_SCANCODE_ESCAPE) doToggle = true;
        }
        for (const auto& pos : mouseClicks) {
            // pause_hit_rect = (pause_x-6, 0, 108, 32)：图标与旁边“暂停/继续”文字同属热区
            if (pos.x >= pauseX - 6.0f && pos.x <= pauseX + 102.0f && pos.y >= 0.0f && pos.y <= 32.0f) doToggle = true;
        }
        if (doToggle) togglePause();
        if (!keyDownEvents.empty()) sess.hintDismissed = true;

        if (!sess.paused && sess.core->end() == 0) {
            sess.core->updateMs(dtMs, collectKeyInput());
            sess.clock.update(dtMs);
            sess.hintElapsedMs += dtMs;
        }
        if (sess.core->end() != 0) sess.clock.stoprecord();
    }

    syncSingleVisuals(sess.paused ? 0.0 : dtMs);
}

void TetrisApplication::Impl::syncSingleVisuals(double tweenDtMs) {
    auto& sess = *single;
    ecs::Scene* s = scenes["game"].get();
    const auto& core = *sess.core;

    syncBoardView(s, sess.boardView, core, tweenDtMs);

    setLabelText(s, sess.scoreLabel, "得分：" + std::to_string(core.score()));
    const bool isStored = (core.skillMode() == SkillMode::Stored);
    setLabelText(s, sess.skillLabel, "技能：" + std::to_string(core.skills()));
    setEnabled(s, sess.skillLabel, isStored);

    float mx = 0, my = 0;
    getMousePixel(mx, my);
    const float pauseX = 640.0f / 3.0f;
    const bool pauseHover = (core.end() == 0 && mx >= pauseX - 6.0f && mx <= pauseX + 102.0f && my >= 0.0f && my <= 32.0f);
    const std::string status = core.end() != 0 ? "已结束" : (sess.paused ? "继续" : "暂停");
    setLabelText(s, sess.statusLabel, status);
    setLabelColor(s, sess.statusLabel, pauseHover ? C(255, 245, 150) : C(255, 255, 255));

    if (core.end() == 0) {
        setImageSurface(s, sess.pauseImg, loadUiImage(sess.pauseIconLook ? "pause" : "continue",
                                                      sess.pauseIconLook ? "pause.jpeg" : "continue.jpeg"), 28.0f, 28.0f);
    }
    setEnabled(s, sess.pauseBorder, core.end() == 0);
    setEnabled(s, sess.pauseImg, core.end() == 0);

    const std::string timeText = core.end() != 0 ? "本局结束" : "用时：" + std::to_string(sess.clock.getrecordstime()) + "s";
    setLabelText(s, sess.timeLabel, timeText);
    setLabelPosition(s, sess.timeLabel, 640.0f - 12.0f - approxTextWidth(timeText, 20) * 0.5f, 18.0f);

    // Toast
    const bool showToast = core.toastTimerMs() > 0.0 && !core.toastText().empty() && core.end() == 0;
    setLabelText(s, sess.toastLabel, core.toastText());
    setEntitiesVisible(s, {sess.toastBox, sess.toastBorder, sess.toastLabel}, showToast);
    if (showToast) {
        const float bw = approxTextWidth(core.toastText(), 20) + 24.0f, bh = 36.0f;
        const glm::vec2 pos = centerForPoint(320.0f, 222.0f);
        for (Entity e : {sess.toastBorder, sess.toastBox}) {
            if (auto* tc = ecs::getComponentPtr<Transform2DComp>(s, e)) {
                const bool isBorder = (e == sess.toastBorder);
                tc->transform.position = pos;
                tc->transform.scale = glm::vec2(isBorder ? bw + 2.0f : bw, isBorder ? bh + 2.0f : bh);
            }
        }
    }

    // 暂停覆盖层与开局提示
    setEntitiesVisible(s, {sess.pausePanel, sess.pauseText}, sess.paused && core.end() == 0);
    const bool showHint = (core.end() == 0 && !sess.paused && !sess.hintDismissed && sess.hintElapsedMs < 8000.0);
    setEntitiesVisible(s, sess.hintEntities, showHint);

    // 结束覆盖层与按钮
    const bool ended = (core.end() != 0);
    setEnabled(s, sess.overImage, ended);
    setEnabled(s, sess.resultBar, ended);
    setEnabled(s, sess.resultLine, ended);
    sess.restartBtn.sync(*this, s, false, ended);
    sess.menuBtn.sync(*this, s, false, ended);
}

void TetrisApplication::Impl::leaveSessionToMenu() {
    single.reset(); // 先释放会话内部对象与视图引用（实体在 clearTracked 中清理）
    battle.reset();
    enterMenuStage(MenuStage::MainMenu);
}

// ================= 限时对战会话实现 =================

void TetrisApplication::Impl::enterBattleSession(SkillMode mode, int keeptime) {
    const std::string caption = "俄罗斯方块 - 对战 P1:WASD+空格 P2:方向键+Enter Esc暂停";
    const auto names = tetris::loadBindingNames(DATA_PATH); // getkeys(2) = indices 5..14
    std::array<int, 5> kP1{}, kP2{};
    for (int i = 0; i < 5; ++i) kP1[i] = static_cast<int>(bindingNameToScancode(names[5 + i]));
    for (int i = 0; i < 5; ++i) kP2[i] = static_cast<int>(bindingNameToScancode(names[10 + i]));

    const uint32_t seed1 = static_cast<uint32_t>(randomSeed());
    const uint32_t seed2 = seed1 + 1u; // 与修后版 seed2 = seed + 1 思路一致

    BattleSession sess;
    sess.mode = mode;
    sess.keeptime = keeptime;
    sess.g1 = std::make_unique<tetris::TetrisCore>(
        makeBoardConfigForSingleKeys(kP1, kP1, 1, mode, seed1, false));
    sess.g2 = std::make_unique<tetris::TetrisCore>(
        makeBoardConfigForSingleKeys(kP2, kP2, 1, mode, seed2, false));
    sess.judge = std::make_unique<tetris::BattleJudge>(keeptime);
    battle = std::move(sess);

    switchScreen("battle", 1312.0f, 576.0f, caption);
    ecs::Scene* s = scenes["battle"].get();
    battle->board1.destroyDynamic(s);
    battle->board2.destroyDynamic(s);
    clearTracked(s);
    battle->decorEntities.clear();
    rebuildBattleSessionWidgets(caption);
}

void TetrisApplication::Impl::rebuildBattleSessionWidgets(const std::string& caption) {
    (void)caption;
    ecs::Scene* s = scenes["battle"].get();
    auto& sess = *battle;

    buildDecorRects(s, 0.0f, 32.0f, C(0, 100, 100), sess.decorEntities);   // 左盘底色 (0,100,100)
    buildDecorRects(s, 672.0f, 32.0f, C(0, 0, 100), sess.decorEntities);  // 右盘底色 (0,0,100)
    sess.decorEntities.push_back(makeRect(s, 640.0f, 32.0f, 32.0f, 544.0f, C(255, 255, 0), 3)); // 黄色分隔条

    const float pauseX = 1312.0f * 0.5f - 16.0f; // 640
    sess.pauseBorder = makeRect(s, pauseX, 0.0f, 32.0f, 32.0f, C(140, 255, 155), 5);
    sess.pauseImg = makeImage(s, loadUiImage("pause", "pause.jpeg"), pauseX + 2.0f, 2.0f, 28.0f, 28.0f, 6);
    sess.timeLabel = makeLabel(s, "", 1200.0f, 18.0f, 20, C(255, 255, 255), 20);

    sess.pausePanel = makeRect(s, 0.0f, 0.0f, 220.0f, 56.0f, C(0, 0, 0, 170), 10, false);
    if (auto* tc = ecs::getComponentPtr<Transform2DComp>(s, sess.pausePanel)) {
        tc->transform.position = centerForPoint(656.0f, 288.0f);
    }
    sess.pauseText = makeLabel(s, "已暂停", 656.0f, 288.0f, 28, C(255, 255, 255), 25, false);

    sess.leftResultImg = makeImage(s, loadUiImage("over", "over.png"), 0.0f, 32.0f, 640.0f, 544.0f, 15, false);
    sess.rightResultImg = makeImage(s, loadUiImage("over", "over.png"), 672.0f, 32.0f, 640.0f, 544.0f, 15, false);
    sess.resultBar = makeRect(s, 0.0f, 476.0f, 1312.0f, 100.0f, C(18, 22, 32), 16, false);
    sess.resultLine = makeRect(s, 0.0f, 476.0f, 1312.0f, 2.0f, C(220, 190, 70), 17, false);
    sess.bannerLabel = makeLabel(s, "", 656.0f, 500.0f, 24, C(255, 230, 100), 26, false);

    const float startX = (1312.0f - 408.0f) * 0.5f; // 452
    sess.restartBtn.build(*this, s, "再来一局 (R)", startX, 520.0f, 180.0f, 44.0f, 20, false, 18);
    sess.menuBtn.build(*this, s, "返回主菜单 (Esc)", startX + 204.0f, 520.0f, 204.0f, 44.0f, 20, false, 18);
}

void TetrisApplication::Impl::updateBattleSession(double dtMs) {
    auto& sess = *battle;
    auto togglePause = [&]() {
        if (sess.judge->finished()) return;
        sess.paused = !sess.paused;
        sess.pauseIconLook = !sess.pauseIconLook;
    };
    auto isRestartKey = [](SDL_Scancode sc) {
        return sc == SDL_SCANCODE_R || sc == SDL_SCANCODE_SPACE ||
               sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER;
    };

    if (sess.judge->finished()) {
        bool doRestart = false, toMenu = false;
        for (SDL_Scancode sc : keyDownEvents) {
            if (isRestartKey(sc)) doRestart = true;
            else if (sc == SDL_SCANCODE_ESCAPE || sc == SDL_SCANCODE_M) toMenu = true;
        }
        if (sess.restartBtn.clicked()) doRestart = true;
        else if (sess.menuBtn.clicked()) toMenu = true;
        if (toMenu) { leaveSessionToMenu(); return; }
        if (doRestart) {
            enterBattleSession(sess.mode, sess.keeptime);
            return;
        }
    } else {
        bool doToggle = false;
        for (SDL_Scancode sc : keyDownEvents) {
            if (sc == SDL_SCANCODE_ESCAPE) doToggle = true;
        }
        for (const auto& pos : mouseClicks) {
            if (pos.x >= 640.0f && pos.x <= 672.0f && pos.y >= 0.0f && pos.y <= 32.0f) doToggle = true;
        }
        if (doToggle) togglePause();

        if (!sess.paused && !sess.judge->finished()) {
            const tetris::KeyInputState input = collectKeyInput();
            sess.g1->updateMs(dtMs, input);
            sess.g2->updateMs(dtMs, input);
            sess.judge->update(dtMs, sess.g1->score(), sess.g2->score(),
                               sess.g1->end() != 0, sess.g2->end() != 0);
        }
    }

    syncBattleVisuals(sess.paused ? 0.0 : dtMs);
}

void TetrisApplication::Impl::syncBattleVisuals(double tweenDtMs) {
    auto& sess = *battle;
    ecs::Scene* s = scenes["battle"].get();

    syncBoardView(s, sess.board1, *sess.g1, tweenDtMs);
    syncBoardView(s, sess.board2, *sess.g2, tweenDtMs);

    if (!sess.judge->finished()) {
        setImageSurface(s, sess.pauseImg,
                        loadUiImage(sess.pauseIconLook ? "pause" : "continue",
                                    sess.pauseIconLook ? "pause.jpeg" : "continue.jpeg"), 28.0f, 28.0f);
    }
    setEnabled(s, sess.pauseBorder, !sess.judge->finished());
    setEnabled(s, sess.pauseImg, !sess.judge->finished());

    const std::string timeText = sess.judge->statusText();
    setLabelText(s, sess.timeLabel, timeText);
    setLabelPosition(s, sess.timeLabel, 1312.0f - 14.0f - approxTextWidth(timeText, 20) * 0.5f, 18.0f);

    setEntitiesVisible(s, {sess.pausePanel, sess.pauseText}, sess.paused && !sess.judge->finished());

    const bool finished = sess.judge->finished();
    setEnabled(s, sess.leftResultImg, finished);
    setEnabled(s, sess.rightResultImg, finished);
    setEnabled(s, sess.resultBar, finished);
    setEnabled(s, sess.resultLine, finished);
    setEnabled(s, sess.bannerLabel, finished);
    sess.restartBtn.sync(*this, s, false, finished);
    sess.menuBtn.sync(*this, s, false, finished);

    if (finished) {
        SDL_Surface* leftImg = nullptr;
        SDL_Surface* rightImg = nullptr;
        std::string banner;
        const std::string& outcome = sess.judge->outcome();
        if (outcome == "p1") {
            leftImg = loadUiImage("win", "win.png");
            rightImg = loadUiImage("lose", "lose.png");
            banner = "玩家 1 胜利";
        } else if (outcome == "p2") {
            leftImg = loadUiImage("lose", "lose.png");
            rightImg = loadUiImage("win", "win.png");
            banner = "玩家 2 胜利";
        } else {
            leftImg = loadUiImage("over", "over.png");
            rightImg = loadUiImage("over", "over.png");
            banner = "平局";
        }
        setImageSurface(s, sess.leftResultImg, leftImg, 640.0f, 544.0f);
        setImageSurface(s, sess.rightResultImg, rightImg, 640.0f, 544.0f);
        setLabelText(s, sess.bannerLabel, banner);
    }
}

void TetrisApplication::Impl::updateLogo(double dtMs) {
    logoElapsedMs += dtMs;
    // 任意非 repeat 按键或鼠标点击立即跳过 Logo，或满 2.0s 自动进入主菜单
    if (logoElapsedMs >= 2000.0 || !keyDownEvents.empty() || !mouseClicks.empty()) {
        enterMenuStage(MenuStage::MainMenu);
    }
}

// ================= TetrisApplication 公开接口 =================

TetrisApplication::TetrisApplication() : m_impl(std::make_unique<Impl>()) {
}

TetrisApplication::~TetrisApplication() {
    if (m_impl && m_impl->running) {
        // 显式析构顺序：1) 注销并 end 所有场景（TextLabelSystem 在此释放自己管理的文字 surface）
        for (const auto& name : m_impl->sceneManager.sceneNames()) {
            m_impl->sceneManager.unregisterScene(name);
        }
        for (auto& [name, scenePtr] : m_impl->scenes) {
            if (scenePtr) scenePtr->end();
        }
        m_impl->scenes.clear();
        // 2) 释放渲染与文字系统（Render2DPass 在此释放所有 GPU 纹理与管线）
        m_impl->ownedSystems.clear();

        // 3) 最后释放本类拥有的全部 SDL_Surface 源贴图（此时 GPU 侧引用已全部销毁）
        for (SDL_Surface*& s : m_impl->blockSurfaces) {
            if (s != nullptr) SDL_DestroySurface(s);
            s = nullptr;
        }
        if (m_impl->whiteSurface != nullptr) {
            SDL_DestroySurface(m_impl->whiteSurface);
            m_impl->whiteSurface = nullptr;
        }
        for (auto& [key, img] : m_impl->uiImages) {
            if (img != nullptr) SDL_DestroySurface(img);
        }
        m_impl->uiImages.clear();
        for (auto& [key, surf] : m_impl->solidSurfaces) {
            if (surf != nullptr) SDL_DestroySurface(surf);
        }
        m_impl->solidSurfaces.clear();
        m_impl->running = false;
    }
    std::cout << "TetrisApplication shutdown" << std::endl;
}

void TetrisApplication::init() {
    SDL_Window* window = ApplicationContext::getInstance().get<SDL_Window*>("window");
    const auto config = ApplicationContext::getInstance().get<TetrisConfig>("tetris.config");
    m_impl->window = window;
    m_impl->uiSystem.window = window;
    SDL_SetWindowSurfaceVSync(window, config.VSYNC);

    const char* paths[5] = {
        "assets/texture/tetris/pink_block.jpeg",
        "assets/texture/tetris/red_block.jpeg",
        "assets/texture/tetris/green_block.jpeg",
        "assets/texture/tetris/blue_block.jpeg",
        "assets/texture/tetris/yellow_block.jpeg"
    };
    for (int i = 0; i < 5; ++i) {
        m_impl->blockSurfaces[i] = IMG_Load(paths[i]);
        if (m_impl->blockSurfaces[i] == nullptr) {
            throw std::runtime_error(std::string("方块贴图加载失败 ") + paths[i] + "：" + SDL_GetError());
        }
    }
    m_impl->whiteSurface = IMG_Load("assets/texture/tetris/white_block.jpg");
    if (m_impl->whiteSurface == nullptr) {
        throw std::runtime_error(std::string("技能白块贴图加载失败：") + SDL_GetError());
    }

    // 共享系统：SdlGpuRenderSystem 与 TextLabelSystem 各实例化一次，由 SceneManager 在各命名场景间切换重绑
    m_impl->ownedSystems.push_back(std::make_unique<SdlGpuRenderSystem>());
    m_impl->ownedSystems.push_back(std::make_unique<TextLabelSystem>());

    m_impl->enterLogo();
    m_impl->running = true;
    std::cout << "TetrisApplication init success（复刻 tetris_fixed 完整界面与玩法）" << std::endl;
}

void TetrisApplication::fixed_update(double deltaTime) {
    m_impl->sceneManager.fixed_update(deltaTime);
}

void TetrisApplication::update(double deltaTime) {
    if (!m_impl->running || m_impl->quitFlag) return;

    // 与修后版 main.py begin_frame 一致：dt_ms 截断到 [0, MAX_FRAME_MS(100)]
    const double dtMs = std::min(std::max(0.0, deltaTime * 1000.0), MAX_FRAME_MS);

    // 每帧只驱动“当前”屏幕逻辑：若本帧触发切屏，旧屏幕消费完事件后立即完成切换，新屏幕从下一帧开始响应，
    // 与修后版各界面独立 while 循环消费 pygame.event.get() 的隔离语义一致。
    const std::string screenAtFrameStart = m_impl->currentScreen;
    ecs::Scene* activeScene = nullptr;
    if (const auto it = m_impl->scenes.find(screenAtFrameStart); it != m_impl->scenes.end()) {
        activeScene = it->second.get();
    }

    // 先刷新 UiButtonComp 的 hovered/clicked（供本帧业务点击判断消费；update 末尾自动清 input 瞬时量）
    if (activeScene != nullptr) {
        m_impl->uiSystem.scene = activeScene;
        m_impl->uiSystem.logicalWidth = m_impl->screenW;
        m_impl->uiSystem.logicalHeight = m_impl->screenH;
        m_impl->uiSystem.update(dtMs / 1000.0);
    }

    if (screenAtFrameStart == "logo") m_impl->updateLogo(dtMs);
    else if (screenAtFrameStart == "menu") m_impl->updateMenu();
    else if (screenAtFrameStart == "time") m_impl->updateTimeInput();
    else if (screenAtFrameStart == "settings") m_impl->updateSettings();
    else if (screenAtFrameStart == "help") m_impl->updateHelp();
    else if (screenAtFrameStart == "game" && m_impl->single) m_impl->updateSingleSession(dtMs);
    else if (screenAtFrameStart == "battle" && m_impl->battle) m_impl->updateBattleSession(dtMs);

    // 推进当前活跃场景的纯数据补间（压实滑落 / 落块缩放）
    if (activeScene != nullptr) {
        m_impl->tweenSystem.scene = activeScene;
        m_impl->tweenSystem.update(dtMs / 1000.0);
    }

    // 驱动当前场景的 ECS 系统（TextLabelSystem 把 TextLabelComp 同步为可渲染文字 surface）
    m_impl->sceneManager.update(dtMs / 1000.0);

    // 本帧事件消费完毕清空瞬时队列，绝不漏给切换后的新屏幕
    m_impl->keyDownEvents.clear();
    m_impl->mouseClicks.clear();
}

void TetrisApplication::draw() {
    m_impl->sceneManager.draw();
}

void TetrisApplication::handleEvent(const SDL_Event& event) {
    if (!m_impl) return;
    m_impl->uiSystem.input().handleEvent(event);
    if (event.type == SDL_EVENT_KEY_DOWN) {
        if (!event.key.repeat) m_impl->keyDownEvents.push_back(event.key.scancode);
    } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        if (event.button.button == SDL_BUTTON_LEFT) {
            m_impl->mouseClicks.emplace_back(static_cast<float>(event.button.x),
                                             static_cast<float>(event.button.y));
        }
    }
}

bool TetrisApplication::quitRequested() const {
    return m_impl && m_impl->quitFlag;
}
