#ifndef GAMEENGINEQ_VN_SCRIPT_LOADER_H
#define GAMEENGINEQ_VN_SCRIPT_LOADER_H

#include <string>
#include <unordered_map>
#include <vector>

#include "VnCommands.h"

struct lua_State;

namespace vn {

    using VnScriptMap = std::unordered_map<std::string, std::vector<VnCommand>>;

    // 从多个 Lua 剧本文件加载纯数据脚本表并合并成 C++ VnScriptMap。
    // 每个 Lua 文件约定 `return { [脚本名] = { {cmd="say", ...}, ... }, ... }`。
    // 同名脚本集后加载的文件覆盖先加载的（与原作合并表行为一致）。
    // scriptDir 用于自动补入 package.path（支持 require("helpers")）。
    bool loadVnScriptsFromLuaFiles(lua_State* L,
                                   const std::vector<std::string>& files,
                                   const std::string& scriptDir,
                                   VnScriptMap& outScripts,
                                   std::string* errorMessage = nullptr);

} // namespace vn

#endif // GAMEENGINEQ_VN_SCRIPT_LOADER_H
