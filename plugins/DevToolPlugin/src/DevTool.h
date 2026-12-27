#pragma once

#include <functional>
#include <string>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_scancode.h>

#include "ecs/Entity.h"
#include "ecs/Scene.h"

namespace devtool {

// 反馈点附近的命名实体摘要（按离反馈者距离升序）
struct NearbyEntityInfo {
    Entity entity = 0;
    std::string name;
    float distance = 0.0f;
    glm::vec3 worldPos{0.0f, 0.0f, 0.0f};
};

// 纯函数：收集 origin 半径 radius 内挂了非空 ecs::Name 和 Transform3DComp 的实体，按距离升序取前 maxCount 个。
std::vector<NearbyEntityInfo> collectNearbyNamedEntities(
        ecs::Scene* scene, glm::vec3 origin, float radius, int maxCount,
        const std::vector<std::string>& excludePrefixes = {});

// 游戏侧提供给 F8 写入记录的上下文（插件不硬编码任何游戏内部状态）
struct FeedbackContext {
    glm::vec3 position{0.0f, 0.0f, 0.0f};
    float yawDeg = 0.0f;
    float pitchDeg = 0.0f;
    std::string areaTitle;     // 当前屏幕顶部区域/房间名（或所在位置名）
    std::string interactHint;  // 当前屏幕上的交互提示文本（可为空）
    std::string note;          // 游戏自定义补充（如模式、楼层）
};

struct Config {
    std::string outputDir = "feedback";      // 相对工作目录或绝对路径；自动创建目录
    SDL_Scancode hotReloadKey = SDL_SCANCODE_F5;
    SDL_Scancode feedbackKey = SDL_SCANCODE_F8;
    float nearbyRadius = 8.0f;               // 附近命名实体搜索半径（米）
    int nearbyMaxCount = 8;                  // 最多记录前多少个最近实体
    bool captureScreenshot = true;           // F8 是否抓取窗口画面 PNG（失败自动回退 BMP；不支持平台只写文本）
    std::vector<std::string> excludeNamePrefixes; // 附近实体列表忽略的 Name 前缀（如子零件 "part:"）

    // F8 备注输入条：按下 F8 瞬间立即截图与拍快照，随后弹出底条让玩家输入文字备注（SDL_StartTextInput，支持中文 IME）。
    //   Enter 保存（带备注）；Esc 直接保存本条（不写备注，绝不丢点，也不会触发宿主退出）。
    bool promptRemarkOnF8 = true;            // false 时按 F8 立即无备注落盘（纯快捷模式）
    std::string fontPath = "assets/font/1.ttf";
    glm::vec2 hudPixelSize{1280.0f, 720.0f};  // 输入条换算屏幕像素 -> 世界坐标的参考逻辑分辨率
    glm::vec2 hudWorldCenter{0.0f, 0.0f};     // 2D 相机居中原点对应的世界中心偏移
    int maxRemarkBytes = 140;                // 备注最大 UTF-8 字节数（约 45 汉字），防止撑破输入条
};

class DevTool {
public:
    DevTool() = default;
    ~DevTool();

    void configure(const Config& cfg) { config_ = cfg; }
    void setHotReloadHandler(std::function<bool(std::string&)> fn) { hotReloadHandler_ = std::move(fn); }
    void setFeedbackContextProvider(std::function<FeedbackContext()> fn) { contextProvider_ = std::move(fn); }
    void setNoticeHandler(std::function<void(const std::string&)> fn) { noticeHandler_ = std::move(fn); }

    // 每帧在宿主 update() 中调用（放在游戏处理 Esc/快捷键之前）。打字期间返回的 blocksGameInput() 让宿主跳过游戏快捷键。
    void update(SDL_Window* window, ecs::Scene* scene);
    // 宿主的 handleEvent 开头调用：返回 true 表示事件已被备注输入条消费，宿主不要再处理（防左键锁鼠标/视角乱转）。
    bool handleEvent(const SDL_Event& event);

    [[nodiscard]] bool isCapturingText() const { return capturingRemark_; }
    [[nodiscard]] bool blocksGameInput() const { return blocksInputThisFrame_; }

    // 主动立即落盘一条反馈（不带用户打字备注；F8 若配置 promptRemarkOnF8=false 也走这里）。测试可直接调用。
    bool triggerFeedback(SDL_Window* window, ecs::Scene* scene, std::string& summaryOut, std::string& imagePathOut);

    // F8 动作：拍快照截图并开始备注输入（已处于输入状态时忽略重复 F8）。config.promptRemarkOnF8=false 时立即落盘。
    void startFeedbackCapture(SDL_Window* window, ecs::Scene* scene);
    // 结束备注并落盘：remark 为用户备注文本（传 "" 表示无备注直接存），使用 startFeedbackCapture 时保存的快照。
    bool finishFeedbackCapture(const std::string& remark, std::string& summaryOut);

    bool triggerHotReload();

private:
    struct PendingSnapshot {
        bool active = false;
        int seq = 0;
        std::string seqBuf, tag, timeStr, imagePath, shotNote;
        FeedbackContext ctx;
        std::vector<NearbyEntityInfo> nearby;
    };

    Config config_;
    std::function<bool(std::string&)> hotReloadHandler_;
    std::function<FeedbackContext()> contextProvider_;
    std::function<void(const std::string&)> noticeHandler_;

    int lastSeq_ = -1;
    bool capturingRemark_ = false;
    bool justClosed_ = false;
    bool blocksInputThisFrame_ = false;
    PendingSnapshot pending_;
    std::string pendingRemark_;
    std::string composition_;
    std::string lastShownBodyText_;

    ecs::Scene* overlayScene_ = nullptr;    // 借用宿主 Scene（要求宿主在 scene 析构前先析构 DevTool，CityApplication 已保证）
    std::vector<Entity> overlayEntities_;   // 底条背景 + 标题标签 + 正文标签（析构时由本类销毁）
    SDL_Window* textInputWindow_ = nullptr; // 已对本窗口调用 SDL_StartTextInput，关闭时配对 Stop

    void notify(const std::string& text);
    void ensureSeqInitialized();
    glm::vec2 hudToWorld(float px, float py) const;
    PendingSnapshot prepareSnapshot(SDL_Window* window, ecs::Scene* scene);
    bool writeSnapshot(const PendingSnapshot& snap, const std::string& remark, std::string& summaryOut);
    void ensureOverlayEntities(ecs::Scene* scene);
    void refreshOverlayText(bool force = false);
    void closeOverlay();
};

} // namespace devtool
