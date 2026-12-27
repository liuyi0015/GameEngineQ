#ifndef GAMEENGINEQ_VN_COMMANDS_H
#define GAMEENGINEQ_VN_COMMANDS_H

#include <string>
#include <vector>

#include "VnTypes.h"

namespace vn {

    // Lua 剧本步骤被加载器一次性解析成纯 C++ 命令结构体。
    // 运行期推进完全在 C++ 内进行，不再进入 Lua VM，因此状态快照/回滚/存读档只需拷贝 VnState。
    struct VnCommand {
        // 支持命令：
        // "preload_image", "preload_font", "preload_text", "unload", "show", "remove", "set_color", "set_transform",
        // "anim", "say", "nvl", "menu", "pause", "wait", "jump", "clear_scene"
        std::string cmd;

        std::string id;       // remove / set_color / set_transform / preload_image / preload_text / unload 的资源或显示 id
        std::string path;     // preload_image 文件路径
        std::string fontId;   // preload_text 字体资源 id
        std::string text;     // preload_text / nvl 文本
        std::string charName; // say 说话人
        std::string word;     // say 台词

        std::string target;   // anim 作用的 drawInfo id；jump 的目标脚本名（"quit" 表示退出）
        std::string effect;   // anim 预设：fadeIn / fadeOut / slideX / slideY / shake / float / rotate

        DrawInfoData drawInfo;           // show 完整显示数据
        Color4 color{1.0f, 1.0f, 1.0f, 1.0f};   // set_color 颜色 / nvl 文字颜色
        Color4 bgColor{0.0f, 0.0f, 0.0f, 0.5f}; // nvl 背景颜色
        TransformData transform;         // set_transform 目标变换

        std::vector<MenuOptionData> options; // menu 选项

        double seconds = 0.0; // wait 秒数
        double from = 0.0;    // anim 起始值（各预设已按语义填默认值）
        double to = 1.0;      // anim 结束值
        double duration = 2.0;// anim 时长（秒）
        float intensity = 20.0f;  // shake 幅度（像素）
        float amplitude = 30.0f;  // float 振幅（像素）
        float frequency = 1.0f;   // shake 频率（周期数）
        int wrapWidth = 0;        // preload_text / nvl 换行宽度
        float fontSize = 0.0f;    // preload_font 字号
        float yOffset = 120.0f;   // nvl 文本顶部 y
        std::string resourceType; // unload 资源类型（"texture"/"font"/"text"/"all"）
        bool clearHistory = false; // clear_scene 时是否连同历史记录一起清空
    };

} // namespace vn

#endif // GAMEENGINEQ_VN_COMMANDS_H
