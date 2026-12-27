#include "VnRuntime.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "Easing.h"
#include "Json.h"
#include "VnStateJson.h"

namespace {

    std::string nextAnimId(vn::VnState& s) {
        const std::string base = "anim_" + std::to_string(s.animations.size()) + "_";
        std::string id = base + std::to_string(static_cast<long long>(s.nextScriptIndex));
        int suffix = 0;
        auto exists = [&](const std::string& x) {
            return std::any_of(s.animations.begin(), s.animations.end(),
                               [&](const vn::AnimData& a) { return a.id == x; });
        };
        while (exists(id)) {
            id = base + std::to_string(static_cast<long long>(s.nextScriptIndex)) + "_" + std::to_string(++suffix);
        }
        return id;
    }
}

namespace vn {

    void VnRuntime::reset() {
        state = VnState{};
        historyLog.clear();
        resetScriptStatus();
        quitRequested = false;
        totalTime = 0.0;
    }

    void VnRuntime::resetScriptStatus() {
        pausing = false;
        waitingTime = 0.0;
        pendingScript.clear();
    }

    bool VnRuntime::startScript(const std::string& scriptName, bool resetStoryState) {
        if (scripts.find(scriptName) == scripts.end()) return false;
        if (resetStoryState) {
            state.drawInfos.clear();
            state.animations.clear();
            state.dialogue = DialogueData{};
            historyLog.clear();
        }
        state.scriptTable = scriptName;
        state.nextScriptIndex = 1;
        resetScriptStatus();
        quitRequested = false;
        return true;
    }

    std::string VnRuntime::extractDialogueText(const DialogueData& d) {
        if (d.type == "dialogueBox") {
            if (d.charName.empty()) return d.word;
            return d.charName + "：" + d.word;
        }
        if (d.type == "nvl") {
            return !d.text.empty() ? d.text : d.word;
        }
        if (d.type == "menu") {
            if (!d.text.empty()) return d.text;
            std::string joined = "选项：";
            for (size_t i = 0; i < d.options.size(); ++i) {
                if (i > 0) joined += " / ";
                joined += d.options[i].text;
            }
            return joined;
        }
        return "";
    }

    void VnRuntime::pushHistoryEntry(const std::string& displayText, const VnState& beforeState) {
        HistoryEntry entry;
        entry.displayText = displayText;
        entry.beforeState = beforeState;
        entry.afterState = state;
        historyLog.push_back(std::move(entry));
        while (historyLog.size() > historyLength && historyLength > 0) {
            historyLog.erase(historyLog.begin());
        }
    }

    void VnRuntime::update(double dt) {
        if (dt < 0.0) dt = 0.0;
        totalTime += dt;

        updateAnimations(dt);

        // 计时等待：auto/skip 模式下直接跳过等待
        if (waitingTime > 0.0) {
            if (skipMode) {
                waitingTime = 0.0;
            } else {
                waitingTime -= dt;
                if (waitingTime > 0.0) {
                    // auto 模式缩短等待但不跳过用户暂停
                    if (autoMode) waitingTime = std::min(waitingTime, 0.05);
                    return;
                }
                waitingTime = 0.0;
            }
        }

        if (pausing) {
            if (autoMode || skipMode) {
                // 菜单选项界面不能被 auto/skip 自动跳过（防止替玩家选分支）
                if (state.dialogue.type != "menu") {
                    pausing = false;
                }
            }
            if (pausing) return;
        }

        if (quitRequested) return;

        int executed = 0;
        while (executed < kMaxStepsPerFrame) {
            if (quitRequested) break;

            // 切换待跳转脚本集
            if (!pendingScript.empty()) {
                state.scriptTable = pendingScript;
                state.nextScriptIndex = 1;
                pendingScript.clear();
            }

            const auto it = scripts.find(state.scriptTable);
            if (it == scripts.end()) break;
            const auto& steps = it->second;
            if (state.nextScriptIndex < 1 ||
                static_cast<size_t>(state.nextScriptIndex) > steps.size()) {
                break; // 当前脚本集执行完毕，停留最后一屏
            }

            const int currentIndex = state.nextScriptIndex;
            const VnCommand& cmd = steps[static_cast<size_t>(currentIndex - 1)];
            VnState beforeState;
            const bool isDialogueCmd = (cmd.cmd == "say" || cmd.cmd == "nvl" || cmd.cmd == "menu");
            if (isDialogueCmd) beforeState = state;

            // 先推进索引再执行命令（与原作在步末更新索引一致，防止命令内部读取索引时发生偏移混淆）
            state.nextScriptIndex = currentIndex + 1;
            execute(cmd);
            ++executed;

            if (isDialogueCmd) {
                const std::string text = extractDialogueText(state.dialogue);
                pushHistoryEntry(text, beforeState);
            }

            // 遇到 pause / wait / 菜单选项 则阻塞后续步骤到下一事件
            if (cmd.cmd == "pause" || waitingTime > 0.0 ||
                (state.dialogue.type == "menu" && pendingScript.empty())) {
                break;
            }
            if (cmd.cmd == "jump" && !pendingScript.empty()) {
                // jump 立即在当次循环切换到目标脚本继续推进，若目标是未知脚本会在下一轮安全结束
                if (scripts.find(pendingScript) == scripts.end()) {
                    pendingScript.clear();
                    break;
                }
            }
        }
    }

    void VnRuntime::continueGame() {
        if (state.dialogue.type == "menu") return; // 菜单必须显式选择
        pausing = false;
        if (autoMode || skipMode) waitingTime = 0.0;
    }

    bool VnRuntime::chooseOption(size_t optionIndex) {
        if (state.dialogue.type != "menu" || optionIndex >= state.dialogue.options.size()) {
            return false;
        }
        const MenuOptionData& opt = state.dialogue.options[optionIndex];
        const std::string next = opt.nextScript;
        const std::string chosenText = "选择：" + opt.text;

        // 把选择写进历史记录（保存选择前的场景供需要时回溯）
        VnState beforeState = state;
        VnState afterState = state;
        afterState.dialogue.text = chosenText;
        historyLog.push_back(HistoryEntry{chosenText, beforeState, std::move(afterState)});
        while (historyLog.size() > historyLength && historyLength > 0) {
            historyLog.erase(historyLog.begin());
        }

        state.dialogue = DialogueData{}; // 立即隐藏菜单，避免重复点击
        state.dialogue.text = chosenText;
        pausing = false;
        waitingTime = 0.0;

        if (next == "quit") {
            quitRequested = true;
            return true;
        }
        pendingScript = next;
        return true;
    }

    bool VnRuntime::rollback() {
        if (historyLog.empty()) return false;
        if (historyLog.size() >= 2) {
            return rollbackToHistory(historyLog.size() - 2);
        }
        // 只有一条历史时回退到第一条台词之前的状态
        const VnState before = historyLog[0].beforeState;
        state = before;
        historyLog.clear();
        resetScriptStatus();
        pausing = false; // 让后续 pause 步骤在循环中自然停住，避免卡在 pause 前
        return true;
    }

    bool VnRuntime::rollbackToHistory(size_t index) {
        if (index >= historyLog.size()) return false;
        state = historyLog[index].afterState;
        historyLog.resize(index + 1);
        resetScriptStatus();
        pausing = false; // afterState 索引位于台词之后的 pause 前，循环会立即在 pause 处停住本句
        return true;
    }

    void VnRuntime::clearHistory() {
        historyLog.clear();
    }

    bool VnRuntime::saveToFile(const std::string& filePath, std::string* errorMessage) const {
        try {
            const std::filesystem::path p(filePath);
            if (p.has_parent_path()) {
                std::error_code ec;
                std::filesystem::create_directories(p.parent_path(), ec);
            }
            std::vector<VnState> snapshots;
            snapshots.reserve(historyLog.size());
            for (const auto& h : historyLog) snapshots.push_back(h.afterState);
            // pause 命令本身在自增索引后才置 pausing=true；若停在 pause 上，回退一格让读档后重走该 pause 精确停回原台词
            VnState toSave = state;
            if (pausing && toSave.dialogue.type != "menu" && toSave.nextScriptIndex > 1) {
                toSave.nextScriptIndex -= 1;
            }
            const auto root = saveFileToJson(toSave, snapshots);
            std::ofstream out(filePath, std::ios::binary | std::ios::trunc);
            if (!out.is_open()) {
                if (errorMessage) *errorMessage = "无法写入存档文件: " + filePath;
                return false;
            }
            const std::string text = root.dump(0);
            out.write(text.data(), static_cast<std::streamsize>(text.size()));
            return out.good();
        } catch (const std::exception& e) {
            if (errorMessage) *errorMessage = std::string("存档异常: ") + e.what();
            return false;
        }
    }

    bool VnRuntime::loadFromFile(const std::string& filePath, std::string* errorMessage) {
        std::ifstream in(filePath, std::ios::binary);
        if (!in.is_open()) {
            if (errorMessage) *errorMessage = "存档文件不存在: " + filePath;
            return false;
        }
        std::ostringstream ss;
        ss << in.rdbuf();
        vnjson::Value root;
        if (!vnjson::Value::parse(ss.str(), root, errorMessage)) {
            return false;
        }
        VnState loadedState;
        std::vector<VnState> snapshots;
        if (!saveFileFromJson(root, loadedState, snapshots, errorMessage)) {
            return false;
        }

        state = std::move(loadedState);
        resetScriptStatus();
        historyLog.clear();
        for (auto& snap : snapshots) {
            HistoryEntry e;
            e.displayText = extractDialogueText(snap.dialogue);
            e.beforeState = historyLog.empty() ? snap : historyLog.back().afterState;
            e.afterState = std::move(snap);
            historyLog.push_back(std::move(e));
        }
        // 恢复后让脚本从 nextScriptIndex 继续（通常为台词后的 pause 步骤，会立即停住当前画面等待玩家点击）
        pausing = false;
        quitRequested = false;
        return true;
    }

    DrawInfoData* VnRuntime::findDrawInfo(VnState& s, const std::string& id) {
        for (auto& d : s.drawInfos) {
            if (d.id == id) return &d;
        }
        return nullptr;
    }

    const DrawInfoData* VnRuntime::findDrawInfoConst(const VnState& s, const std::string& id) {
        for (const auto& d : s.drawInfos) {
            if (d.id == id) return &d;
        }
        return nullptr;
    }

    bool VnRuntime::setPropertyByPath(DrawInfoData& info, const std::string& path, double value) {
        const float v = static_cast<float>(value);
        if (path == "color.a") info.color.a = v;
        else if (path == "color.r") info.color.r = v;
        else if (path == "color.g") info.color.g = v;
        else if (path == "color.b") info.color.b = v;
        else if (path == "transform.dstrect.x") info.transform.dst.x = v;
        else if (path == "transform.dstrect.y") info.transform.dst.y = v;
        else if (path == "transform.dstrect.w") info.transform.dst.w = v;
        else if (path == "transform.dstrect.h") info.transform.dst.h = v;
        else if (path == "transform.r") info.transform.r = v;
        else return false;
        return true;
    }

    double VnRuntime::calcValue(const std::string& type, double progress, const std::vector<double>& args) {
        auto arg = [&](size_t i, double def) { return i < args.size() ? args[i] : def; };
        const double t = std::clamp(progress, 0.0, 1.0);
        // 基础缓动与弹跳/弹性曲线统一复用 AnimationPlugin 的 anim:: 纯函数，避免两套公式漂移
        auto lerp = [&](float k) { return arg(0, 0) + (arg(1, 1) - arg(0, 0)) * static_cast<double>(k); };
        const float tf = static_cast<float>(t);
        if (type == "linear") return lerp(anim::linear(tf));
        if (type == "easeInQuad") return lerp(anim::easeInQuad(tf));
        if (type == "easeOutQuad") return lerp(anim::easeOutQuad(tf));
        if (type == "easeInOutQuad") return lerp(anim::easeInOutQuad(tf));
        if (type == "elastic") return lerp(anim::easeOutElastic(tf));
        if (type == "bounce") return lerp(anim::easeOutBounce(tf));
        if (type == "shake") {
            // 参数：originalX, intensity, frequency, decay(非0为衰减)
            const double orig = arg(0, 0);
            const double intensity = arg(1, 20.0);
            const double freq = arg(2, 1.0);
            const double decay = arg(3, 1.0);
            double v = static_cast<double>(anim::oscillateSine(static_cast<float>(t * freq))) * intensity;
            if (decay != 0.0) v *= (1.0 - t);
            return orig + v;
        }
        if (type == "float") {
            // 参数：originalY, amplitude；按周期循环正弦振荡
            const double orig = arg(0, 0);
            const double amp = arg(1, 30.0);
            return orig + static_cast<double>(anim::oscillateSine(static_cast<float>(progress))) * amp;
        }
        return lerp(anim::linear(tf));
    }

    void VnRuntime::updateAnimations(double dt) {
        for (size_t i = 0; i < state.animations.size();) {
            auto& anim = state.animations[i];
            DrawInfoData* info = findDrawInfo(state, anim.drawInfoId);
            if (info == nullptr) {
                // 目标已被 remove 移除：直接清掉动画，不刷错误日志
                state.animations.erase(state.animations.begin() + static_cast<ptrdiff_t>(i));
                continue;
            }
            const double progress = anim.duration > 0.0
                ? (1.0 - anim.remainingTime / anim.duration) : 1.0;
            const double value = calcValue(anim.calculatorType, progress, anim.calculatorArgs);
            setPropertyByPath(*info, anim.objectPath, value);

            anim.remainingTime -= dt;
            if (anim.remainingTime <= 0.0) {
                if (anim.loop) {
                    anim.remainingTime = anim.duration;
                } else {
                    // 精确落到终值（shake 非周期末端直接回初始位更自然：计算器在 t=1 已归零衰减）
                    state.animations.erase(state.animations.begin() + static_cast<ptrdiff_t>(i));
                    continue;
                }
            }
            ++i;
        }
    }

    void VnRuntime::startAnimation(const VnCommand& cmd) {
        AnimData a;
        a.id = nextAnimId(state);
        a.drawInfoId = cmd.target;
        a.duration = cmd.duration > 0.0 ? cmd.duration : 0.01;
        a.remainingTime = a.duration;

        DrawInfoData* info = findDrawInfo(state, cmd.target);
        const double origY = info != nullptr ? info->transform.dst.y : 0.0;

        const std::string& fx = cmd.effect;
        if (fx == "fadeIn") {
            a.objectPath = "color.a"; a.calculatorType = "easeOutQuad";
            a.calculatorArgs = {cmd.from, cmd.to};
        } else if (fx == "fadeOut") {
            a.objectPath = "color.a"; a.calculatorType = "easeOutQuad";
            a.calculatorArgs = {cmd.from, cmd.to};
        } else if (fx == "slideX") {
            a.objectPath = "transform.dstrect.x"; a.calculatorType = "easeOutQuad";
            a.calculatorArgs = {cmd.from, cmd.to};
        } else if (fx == "slideY") {
            a.objectPath = "transform.dstrect.y"; a.calculatorType = "bounce";
            a.calculatorArgs = {cmd.from, cmd.to};
        } else if (fx == "shake") {
            a.objectPath = "transform.dstrect.y"; a.calculatorType = "shake";
            a.calculatorArgs = {origY, cmd.intensity, cmd.frequency, 1.0};
        } else if (fx == "float") {
            a.objectPath = "transform.dstrect.y"; a.calculatorType = "float";
            a.calculatorArgs = {origY, cmd.amplitude};
            a.loop = true;
        } else if (fx == "rotate") {
            a.objectPath = "transform.r"; a.calculatorType = "easeInOutQuad";
            a.calculatorArgs = {cmd.from, cmd.to};
        } else {
            return; // 未知效果安全忽略
        }

        // 立即应用初始值（与原作 animation.animate 行为一致）
        if (info != nullptr) {
            const double initial = calcValue(a.calculatorType, 0.0, a.calculatorArgs);
            setPropertyByPath(*info, a.objectPath, initial);
        }
        state.animations.push_back(std::move(a));
    }

    void VnRuntime::execute(const VnCommand& cmd) {
        if (cmd.cmd == "preload_image" || cmd.cmd == "preload_text" || cmd.cmd == "preload_font") {
            ResourceDecl decl;
            decl.type = (cmd.cmd == "preload_image") ? "texture" :
                        (cmd.cmd == "preload_text" ? "text" : "font");
            decl.id = cmd.id;
            decl.path = cmd.path;
            decl.fontId = cmd.fontId;
            decl.text = cmd.text;
            decl.wrapWidth = cmd.wrapWidth;
            decl.size = cmd.fontSize;
            // 去重替换同类型同 id 声明
            state.resourceDeclarations.erase(
                std::remove_if(state.resourceDeclarations.begin(), state.resourceDeclarations.end(),
                               [&](const ResourceDecl& r) { return r.type == decl.type && r.id == decl.id; }),
                state.resourceDeclarations.end());
            state.resourceDeclarations.push_back(std::move(decl));
        } else if (cmd.cmd == "unload") {
            if (cmd.resourceType == "all" || cmd.resourceType.empty()) {
                state.resourceDeclarations.erase(
                    std::remove_if(state.resourceDeclarations.begin(), state.resourceDeclarations.end(),
                                   [&](const ResourceDecl& r) { return r.id == cmd.id; }),
                    state.resourceDeclarations.end());
            } else {
                state.resourceDeclarations.erase(
                    std::remove_if(state.resourceDeclarations.begin(), state.resourceDeclarations.end(),
                                   [&](const ResourceDecl& r) {
                                       return r.id == cmd.id && r.type == cmd.resourceType;
                                   }),
                    state.resourceDeclarations.end());
            }
        } else if (cmd.cmd == "show") {
            DrawInfoData info = cmd.drawInfo;
            // 同 id 视为更新/替换（原作 findItemById 假定 id 唯一）
            if (DrawInfoData* existing = findDrawInfo(state, info.id)) {
                *existing = std::move(info);
            } else {
                state.drawInfos.push_back(std::move(info));
            }
        } else if (cmd.cmd == "remove") {
            state.drawInfos.erase(
                std::remove_if(state.drawInfos.begin(), state.drawInfos.end(),
                               [&](const DrawInfoData& d) { return d.id == cmd.id; }),
                state.drawInfos.end());
            state.animations.erase(
                std::remove_if(state.animations.begin(), state.animations.end(),
                               [&](const AnimData& a) { return a.drawInfoId == cmd.id; }),
                state.animations.end());
        } else if (cmd.cmd == "set_color") {
            if (DrawInfoData* info = findDrawInfo(state, cmd.id)) info->color = cmd.color;
        } else if (cmd.cmd == "set_transform") {
            if (DrawInfoData* info = findDrawInfo(state, cmd.id)) info->transform = cmd.transform;
        } else if (cmd.cmd == "anim") {
            startAnimation(cmd);
        } else if (cmd.cmd == "say") {
            state.dialogue = DialogueData{};
            state.dialogue.type = "dialogueBox";
            state.dialogue.charName = cmd.charName;
            state.dialogue.word = cmd.word;
        } else if (cmd.cmd == "nvl") {
            state.dialogue = DialogueData{};
            state.dialogue.type = "nvl";
            state.dialogue.text = cmd.text;
            state.dialogue.nvlWrapWidth = cmd.wrapWidth > 0 ? static_cast<float>(cmd.wrapWidth) : 1600.0f;
            state.dialogue.nvlYOffset = cmd.yOffset;
            state.dialogue.nvlTextColor = cmd.color;
            state.dialogue.nvlBgColor = cmd.bgColor;
        } else if (cmd.cmd == "menu") {
            state.dialogue = DialogueData{};
            state.dialogue.type = "menu";
            state.dialogue.options = cmd.options;
            pausing = true; // 菜单等待玩家显式选择
        } else if (cmd.cmd == "pause") {
            pausing = true;
        } else if (cmd.cmd == "wait") {
            waitingTime = cmd.seconds > 0.0 ? cmd.seconds : 0.0;
        } else if (cmd.cmd == "jump") {
            pendingScript = cmd.target;
        } else if (cmd.cmd == "screen") {
            uiRequest = cmd.target;
        } else if (cmd.cmd == "clear_scene") {
            state.drawInfos.clear();
            state.animations.clear();
            state.dialogue = DialogueData{};
            if (cmd.clearHistory) historyLog.clear();
        }
    }

} // namespace vn
