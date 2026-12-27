#ifndef GAMEENGINEQ_VN_TYPES_H
#define GAMEENGINEQ_VN_TYPES_H

#include <string>
#include <vector>

// 视觉小说纯数据模型（可拷贝、可序列化、不含任何指针/函数/Lua 引用）：
// - 与原作 state.lua 对应：drawInfos、dialogue、animations、resourceDeclarations、script_table、next_script_index。
// - 坐标统一为逻辑分辨率 1920x1080、左上角原点（与原作一致）；旋转角度单位为度（顺时针为正，同 SDL_RenderTextureRotated）。
namespace vn {

    constexpr float LOGICAL_W = 1920.0f;
    constexpr float LOGICAL_H = 1080.0f;

    // 图层常量（与原作 global_vars.lua 的 _G.layers 对应）
    namespace layer {
        constexpr int background = 1;
        constexpr int character = 2;
        constexpr int foreground = 3;
        constexpr int ui = 4;
    }

    struct PointF {
        float x = 0.0f;
        float y = 0.0f;
        bool operator==(const PointF&) const = default;
    };

    struct RectF {
        float x = 0.0f;
        float y = 0.0f;
        float w = LOGICAL_W;
        float h = LOGICAL_H;
        bool operator==(const RectF&) const = default;
    };

    struct Color4 {
        float r = 1.0f;
        float g = 1.0f;
        float b = 1.0f;
        float a = 1.0f;
        bool operator==(const Color4&) const = default;
    };

    struct TransformData {
        RectF dst{};
        RectF src{};
        // srcrect 是否在数据中被显式指定；false 时按整张纹理采样（避免默认 1920x1080 裁切大图一角）
        bool srcExplicit = false;
        float r = 0.0f; // 旋转角度（度，顺时针为正）
        PointF center{0.0f, 0.0f}; // 旋转中心相对 dst 左上角的偏移（像素，与原作 transform.center 一致）
        bool flip = false;
        bool operator==(const TransformData&) const = default;
    };

    struct DrawInfoData {
        std::string id;
        int layer = layer::background;
        int order = 0;
        std::string textureId;
        TransformData transform;
        Color4 color{};
        bool enabled = true;
        bool operator==(const DrawInfoData&) const = default;
    };

    struct MenuOptionData {
        std::string text;
        std::string nextScript;
        bool operator==(const MenuOptionData&) const = default;
    };

    // dialogue.type: "none" | "dialogueBox" | "nvl" | "menu"
    struct DialogueData {
        std::string type = "none";
        std::string charName;
        std::string word;
        std::string text; // 菜单选择后记录 "选择：..." 或 NVL 文本
        std::vector<MenuOptionData> options;

        // 菜单样式配置（对应原作 gfuncs:menu 的 config）
        float menuStartY = 400.0f;
        float menuSpacing = 140.0f;
        float menuWidth = 520.0f;
        float menuHeight = 96.0f;
        Color4 optionTextHover{1.0f, 1.0f, 1.0f, 1.0f};
        Color4 optionTextLeave{0.0f, 0.0f, 0.0f, 1.0f};
        Color4 optionBoxHover{1.0f, 0.5f, 0.5f, 1.0f};
        Color4 optionBoxLeave{0.5f, 0.5f, 1.0f, 1.0f};

        // NVL 样式配置
        float nvlWrapWidth = 1600.0f;
        float nvlYOffset = 120.0f;
        Color4 nvlTextColor{1.0f, 1.0f, 1.0f, 1.0f};
        Color4 nvlBgColor{0.0f, 0.0f, 0.0f, 0.5f};

        bool operator==(const DialogueData&) const = default;
    };

    // 资源声明（对应原作 state.resourceDeclarations 各项）：
    // type 为 "texture" / "font" / "text"，字段按 type 取用。
    struct ResourceDecl {
        std::string type;
        std::string id;
        std::string path;    // texture / font 路径
        float size = 0.0f;   // font 字号
        std::string fontId;  // text 使用的字体资源 id
        std::string text;    // text 内容
        int wrapWidth = 0;   // text 换行像素宽度（0 不换行）
        bool operator==(const ResourceDecl&) const = default;
    };

    struct AnimData {
        std::string id;
        std::string drawInfoId;
        std::string objectPath; // 如 "color.a" 或 "transform.dstrect.x" 或 "transform.r"
        double remainingTime = 0.0;
        double duration = 1.0;
        std::string calculatorType = "linear";
        std::vector<double> calculatorArgs;
        bool loop = false;
        bool operator==(const AnimData&) const = default;
    };

    struct VnState {
        std::string scriptTable;     // 当前脚本集名称
        int nextScriptIndex = 1;     // 下一个待执行步骤索引（1 起，与原作一致）
        std::vector<ResourceDecl> resourceDeclarations;
        std::vector<DrawInfoData> drawInfos;
        DialogueData dialogue;
        std::vector<AnimData> animations;

        bool operator==(const VnState&) const = default;
    };

} // namespace vn

#endif // GAMEENGINEQ_VN_TYPES_H
