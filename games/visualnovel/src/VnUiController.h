#ifndef GAMEENGINEQ_VN_UI_CONTROLLER_H
#define GAMEENGINEQ_VN_UI_CONTROLLER_H

#include <string>
#include <unordered_map>
#include <vector>

#include <glm/vec2.hpp>
#include <SDL3/SDL_events.h>

#include "UiSystem.h"
#include "core/VnRuntime.h"
#include "render/VnResourceStore.h"
#include "ecs/Scene.h"

namespace vn {

    // 键盘单帧输入（鼠标事件全部交给 UiPlugin 的 UiInput，由 UiSystem 统一处理按钮与滚轮）
    struct VnInputFrame {
        bool advanceKeyPressed = false; // Space / Enter 本帧刚按下
        bool testKeyPressed = false;    // T 键（主菜单进入测试剧本）
    };

    // 视觉小说界面控制器：所有可见元素都通过 VnEntityFactory 构造为普通 ECS 实体，
    // 按钮交互与滚动容器复用 UiPlugin 的 UiButtonComp / UiScrollViewComp + UiSystem，不手写平行命中数组。
    class VnUiController {
    public:
        VnUiController(ecs::Scene* scene, VnRuntime* runtime, VnResourceStore* resources, SDL_Window* window);
        ~VnUiController();

        VnUiController(const VnUiController&) = delete;
        VnUiController& operator=(const VnUiController&) = delete;

        bool init(std::string* errorMessage = nullptr);
        void update(double dt, const VnInputFrame& input);
        void handleEvent(const SDL_Event& event); // 由 VnApplication::handleEvent 转发原始 SDL 事件给 UiInput
        void shutdown(); // 立即销毁本控制器创建的全部实体（析构前可安全重复调用）

        void doQuickSave();
        void doQuickLoad();

        bool quitRequested() const { return quitLocal || (runtime != nullptr && runtime->quitRequested); }

        std::string screenModeName() const;
        int drawEntityCount() const { return static_cast<int>(drawEntities.size()); }
        int uiEntityCount() const;

    private:
        enum class ScreenMode { Boot, MainMenu, Game, History };

        struct HistoryRow {
            size_t historyIndex = 0; // 对应 runtime->historyLog 下标
            std::string text;
            float yOffset = 0.0f;    // 相对内容顶部偏移
            float height = 0.0f;     // 文本像素高度（逻辑高度）
            SDL_Surface* surface = nullptr;
            float surfaceW = 0.0f;
            float surfaceH = 0.0f;
        };

        ecs::Scene* scene = nullptr;
        VnRuntime* runtime = nullptr;
        VnResourceStore* resources = nullptr;
        SDL_Window* window = nullptr;

        UiSystem uiSystem; // 拥有本场景 UI 的输入缓冲、按钮状态与滚动视图更新（手动驱动 update，不重复注册进 Scene）

        ScreenMode screenMode = ScreenMode::Boot;
        ScreenMode lastBuiltMode = ScreenMode::Boot;
        bool forceUiRebuild = true;
        bool dialogueHidden = false;
        bool quitLocal = false;
        bool pausingBeforeHistory = false;
        bool scrollHistoryToBottomOnOpen = false;

        // 实体组（全部普通 ECS 实体，按组销毁与重建）
        std::unordered_map<std::string, Entity> drawEntities; // 剧本 drawInfos 同步实体（z 从 0 起）
        std::vector<Entity> mainMenuEntities;
        std::vector<Entity> dialogueEntities;
        std::vector<Entity> barEntities;
        std::vector<Entity> historyEntities;
        std::vector<Entity> toastEntities;

        Entity scrollPanelEntity = -1; // 挂 UiScrollViewComp 的历史列表面板实体（随 historyEntities 一起销毁）
        RectF historyPanel{860, 170, 1020, 860};

        DialogueData lastDialogue{};
        bool lastDialogueHidden = false;
        bool lastPausingState = false;
        size_t lastHistorySize = 0;
        float builtHistoryScroll = -1.0f;
        float builtHistoryTotal = -1.0f;
        std::string toastText;
        double toastRemaining = 0.0;
        std::string builtBarSig;
        std::string builtToastText;

        void clearGroup(std::vector<Entity>& group);
        void clearDrawEntities();

        void enterMainMenu();
        void startStory(const std::string& scriptName);
        void openHistory();
        void closeHistory();
        void showToast(const std::string& text, double seconds = 2.5f);
        void handleUiRequest();

        void syncBackgroundEntities();
        void rebuildMainMenuIfNeeded(bool force);
        void rebuildDialogueIfNeeded(bool force);
        void rebuildBarIfNeeded(bool force);
        void rebuildHistoryIfNeeded(bool force);
        void rebuildToastIfNeeded(bool force);
        void updateToastTimer(double dt);
        void rebuildAllGroups();
        void processUiActions(const VnInputFrame& keyInput, bool leftClickRaw, bool rightClickRaw);
    };

} // namespace vn

#endif // GAMEENGINEQ_VN_UI_CONTROLLER_H
