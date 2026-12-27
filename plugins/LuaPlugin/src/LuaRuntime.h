#pragma once

#include <string>

// 直接用 Lua 原生 C API：
// 本插件只需要“打开库 / 跑文件 / 跑字符串 / 调全局函数 / 报错”，
// 不需要 sol2 那套完整的 C++ 绑定（也能避免 sol 3.3.0 与新版 GCC 的兼容问题）。
extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}

// LuaRuntime：面向“剧本脚本”的最小 Lua 宿主。
//
// 设计约束（与项目路线一致）：
// - 只有剧本（vn/scripts/*.lua）跑在 Lua 里，引擎能力不镜像到 Lua；
// - 本类只负责“开一个 state、跑文件、调全局函数、把错误变成字符串”，
//   不包含任何游戏/视觉小说语义，避免和 C++ 侧功能重复。
//
// 用法：
//   auto& lua = LuaRuntime::getInstance();
//   lua.open();
//   lua.doFile("assets/scripts/main.lua");
//   lua.callGlobal("on_boot");
//   lua_State* L = lua.state();   // 需要自己压栈/取返回值时直接用 C API
class LuaRuntime {
public:
    static LuaRuntime& getInstance();

    // 创建 state 并打开标准库（base/package/table/string/math/os/io/debug）。
    // 重复调用安全：已打开时直接返回 true。
    bool open(std::string* errorMessage = nullptr);

    // 执行一个 Lua 文件；出错返回 false 并把错误写入 errorMessage。
    bool doFile(const std::string& path, std::string* errorMessage = nullptr);

    // 执行一段 Lua 代码；出错返回 false 并把错误写入 errorMessage。
    bool doString(const std::string& code, std::string* errorMessage = nullptr);

    // 调用一个无参全局函数；不存在或执行出错都返回 false。
    bool callGlobal(const std::string& functionName, std::string* errorMessage = nullptr);

    // 关闭 state（一般不需要手动调用，进程退出时析构会做）。
    void close();

    [[nodiscard]] bool isOpen() const { return opened; }

    [[nodiscard]] lua_State* state() { return L; }

    ~LuaRuntime();

private:
    LuaRuntime() = default;

    // 取栈顶错误对象转成字符串并弹性出栈（保持栈平衡）。
    std::string popErrorMessage();

    lua_State* L = nullptr;
    bool opened = false;
};
