#ifndef GAMEENGINEQ_VN_RUNTIME_H
#define GAMEENGINEQ_VN_RUNTIME_H

#include <string>
#include <vector>

#include "VnCommands.h"
#include "VnScriptLoader.h"
#include "VnTypes.h"

namespace vn {

    // 历史记录条目：保存一句已呈现台词（或菜单选择）的文本以及呈现前/后的完整场景状态快照。
    // 用于历史列表展示、悬停预览（afterState.drawInfos）和点击回溯（恢复 afterState）。
    struct HistoryEntry {
        std::string displayText;
        VnState beforeState;
        VnState afterState;
    };

    // 纯 C++ 视觉小说剧本运行时（无窗口/渲染/Lua 依赖，可直接单元测试）。
    // 设计：
    // - 每次 update(dt) 先把等待时间与暂停状态推进，然后连续执行步骤直到遇到阻塞（pause/wait/menu）或脚本结束。
    // - 快照回滚与存读档都是纯 C++ 值拷贝，不依赖 Lua 闭包或 Lua 栈。
    class VnRuntime {
    public:
        size_t historyLength = 10000; // 历史记录最大条数（与原作一致）

        VnScriptMap scripts;
        VnState state;
        std::vector<HistoryEntry> historyLog;

        bool pausing = false;
        double waitingTime = 0.0;
        std::string pendingScript;

        bool autoMode = false;
        bool skipMode = false;
        bool quitRequested = false;
        // 剧本通过 {"cmd","screen","target","mainmenu"|"game"} 向 C++ UI 层发出的界面切换请求；UI 消费后清空
        std::string uiRequest;
        double totalTime = 0.0;

        // 清空运行状态与状态数据（保留已加载 scripts 注册表）
        void reset();
        void resetScriptStatus();

        // 从指定脚本名开始（从头第 1 步）；resetStoryState 为 true 时清空画面/对话/动画/历史
        bool startScript(const std::string& scriptName, bool resetStoryState = false);

        // 每帧推进：dt 单位为秒。不直接读系统时钟，保证测试确定性。
        void update(double dt);

        // 玩家点击/空格继续：解除 pause（不解除 menu 的选项阻塞）
        void continueGame();
        // 选择菜单选项；成功返回 true。nextScript == "quit" 时设置 quitRequested。
        bool chooseOption(size_t optionIndex);

        // 单步回退上一句台词/选择；返回是否执行了回退
        bool rollback();
        // 回退到历史记录列表第 index 项（0 起）；恢复该项呈现后的场景快照并截断后续历史
        bool rollbackToHistory(size_t index);
        void clearHistory();

        // 提取对话文本（供历史列表/测试显示）
        static std::string extractDialogueText(const DialogueData& d);

        // 存读档（JSON）。load 成功后恢复当前场景快照并暂停在恢复出的画面上等待玩家继续/选择。
        bool saveToFile(const std::string& filePath, std::string* errorMessage = nullptr) const;
        bool loadFromFile(const std::string& filePath, std::string* errorMessage = nullptr);

    private:
        static constexpr int kMaxStepsPerFrame = 256;

        void execute(const VnCommand& cmd);
        void updateAnimations(double dt);
        void pushHistoryEntry(const std::string& displayText, const VnState& beforeState);
        static DrawInfoData* findDrawInfo(VnState& s, const std::string& id);
        static const DrawInfoData* findDrawInfoConst(const VnState& s, const std::string& id);
        static bool setPropertyByPath(DrawInfoData& info, const std::string& path, double value);
        static double calcValue(const std::string& type, double progress, const std::vector<double>& args);
        void startAnimation(const VnCommand& cmd);
    };

} // namespace vn

#endif // GAMEENGINEQ_VN_RUNTIME_H
