#include "VnScriptLoader.h"

#include "LuaRuntime.h"

namespace {
    using namespace vn;

    std::string luaGetStringField(lua_State* L, int tableIndex, const char* key, const std::string& def = "") {
        tableIndex = lua_absindex(L, tableIndex);
        lua_getfield(L, tableIndex, key);
        std::string out = def;
        if (lua_isstring(L, -1)) {
            const char* s = lua_tostring(L, -1);
            if (s != nullptr) out = s;
        }
        lua_pop(L, 1);
        return out;
    }

    double luaGetNumberField(lua_State* L, int tableIndex, const char* key, double def) {
        tableIndex = lua_absindex(L, tableIndex);
        lua_getfield(L, tableIndex, key);
        double v = def;
        if (lua_isnumber(L, -1)) v = lua_tonumber(L, -1);
        lua_pop(L, 1);
        return v;
    }

    bool luaGetBoolField(lua_State* L, int tableIndex, const char* key, bool def) {
        tableIndex = lua_absindex(L, tableIndex);
        lua_getfield(L, tableIndex, key);
        bool v = def;
        if (lua_isboolean(L, -1)) v = lua_toboolean(L, -1) != 0;
        lua_pop(L, 1);
        return v;
    }

    Color4 readColor(lua_State* L, int index, const Color4& def) {
        if (!lua_istable(L, index)) return def;
        Color4 c;
        c.r = static_cast<float>(luaGetNumberField(L, index, "r", def.r));
        c.g = static_cast<float>(luaGetNumberField(L, index, "g", def.g));
        c.b = static_cast<float>(luaGetNumberField(L, index, "b", def.b));
        c.a = static_cast<float>(luaGetNumberField(L, index, "a", def.a));
        return c;
    }

    Color4 readColorField(lua_State* L, int tableIndex, const char* key, const Color4& def) {
        tableIndex = lua_absindex(L, tableIndex);
        lua_getfield(L, tableIndex, key);
        Color4 out = readColor(L, lua_gettop(L), def);
        lua_pop(L, 1);
        return out;
    }

    RectF readRect(lua_State* L, int index, const RectF& def) {
        if (!lua_istable(L, index)) return def;
        RectF r = def;
        r.x = static_cast<float>(luaGetNumberField(L, index, "x", def.x));
        r.y = static_cast<float>(luaGetNumberField(L, index, "y", def.y));
        r.w = static_cast<float>(luaGetNumberField(L, index, "w", def.w));
        r.h = static_cast<float>(luaGetNumberField(L, index, "h", def.h));
        return r;
    }

    RectF readRectField(lua_State* L, int tableIndex, const char* key, const RectF& def) {
        tableIndex = lua_absindex(L, tableIndex);
        lua_getfield(L, tableIndex, key);
        RectF out = readRect(L, lua_gettop(L), def);
        lua_pop(L, 1);
        return out;
    }

    TransformData readTransformTable(lua_State* L, int tableIndex) {
        TransformData t{};
        if (!lua_istable(L, tableIndex)) return t;
        tableIndex = lua_absindex(L, tableIndex);
        t.dst = readRectField(L, tableIndex, "dstrect", t.dst);
        t.src = readRectField(L, tableIndex, "srcrect", t.src);
        lua_getfield(L, tableIndex, "srcrect");
        t.srcExplicit = lua_istable(L, -1);
        lua_pop(L, 1);
        t.r = static_cast<float>(luaGetNumberField(L, tableIndex, "r", 0.0));
        lua_getfield(L, tableIndex, "center");
        if (lua_istable(L, -1)) {
            t.center.x = static_cast<float>(luaGetNumberField(L, lua_gettop(L), "x", 0.0));
            t.center.y = static_cast<float>(luaGetNumberField(L, lua_gettop(L), "y", 0.0));
        }
        lua_pop(L, 1);
        t.flip = luaGetBoolField(L, tableIndex, "flip", false);
        return t;
    }

    TransformData readTransformField(lua_State* L, int tableIndex, const char* key) {
        tableIndex = lua_absindex(L, tableIndex);
        lua_getfield(L, tableIndex, key);
        TransformData t = readTransformTable(L, lua_gettop(L));
        lua_pop(L, 1);
        return t;
    }

    DrawInfoData readDrawInfoTable(lua_State* L, int tableIndex) {
        DrawInfoData d{};
        tableIndex = lua_absindex(L, tableIndex);
        d.id = luaGetStringField(L, tableIndex, "id", "");
        d.layer = static_cast<int>(luaGetNumberField(L, tableIndex, "layer", layer::background));
        d.order = static_cast<int>(luaGetNumberField(L, tableIndex, "order", 0));
        d.textureId = luaGetStringField(L, tableIndex, "textureId", "");
        d.color = readColorField(L, tableIndex, "color", d.color);
        d.enabled = luaGetBoolField(L, tableIndex, "enabled", true);
        lua_getfield(L, tableIndex, "transform");
        if (lua_istable(L, -1)) {
            d.transform = readTransformTable(L, lua_gettop(L));
        } else {
            d.transform = TransformData{};
        }
        lua_pop(L, 1);
        return d;
    }

    bool parseCommandTable(lua_State* L, int tableIndex, VnCommand& out, std::string* err) {
        if (!lua_istable(L, tableIndex)) {
            if (err) *err = "剧本步骤不是 table";
            return false;
        }
        tableIndex = lua_absindex(L, tableIndex);
        out = VnCommand{};
        out.cmd = luaGetStringField(L, tableIndex, "cmd", "");
        out.id = luaGetStringField(L, tableIndex, "id", "");
        out.path = luaGetStringField(L, tableIndex, "path", "");
        out.fontId = luaGetStringField(L, tableIndex, "fontId", "");
        out.text = luaGetStringField(L, tableIndex, "text", "");
        out.charName = luaGetStringField(L, tableIndex, "char", "");
        out.word = luaGetStringField(L, tableIndex, "word", "");
        out.target = luaGetStringField(L, tableIndex, "target", "");
        out.effect = luaGetStringField(L, tableIndex, "effect", "");
        out.seconds = luaGetNumberField(L, tableIndex, "seconds", 0.0);
        out.from = luaGetNumberField(L, tableIndex, "from", 0.0);
        out.to = luaGetNumberField(L, tableIndex, "to", 1.0);
        out.duration = luaGetNumberField(L, tableIndex, "duration", 2.0);
        out.intensity = static_cast<float>(luaGetNumberField(L, tableIndex, "intensity", 20.0));
        out.amplitude = static_cast<float>(luaGetNumberField(L, tableIndex, "amplitude", 30.0));
        out.frequency = static_cast<float>(luaGetNumberField(L, tableIndex, "frequency", 1.0));
        out.wrapWidth = static_cast<int>(luaGetNumberField(L, tableIndex, "wrapWidth", 0));
        out.fontSize = static_cast<float>(luaGetNumberField(L, tableIndex, "fontSize", 0.0));
        out.yOffset = static_cast<float>(luaGetNumberField(L, tableIndex, "yOffset", 120.0));
        out.resourceType = luaGetStringField(L, tableIndex, "resourceType", "");
        out.clearHistory = luaGetBoolField(L, tableIndex, "clearHistory", false);
        out.color = readColorField(L, tableIndex, "color", Color4{1, 1, 1, 1});
        out.bgColor = readColorField(L, tableIndex, "bgColor", Color4{0, 0, 0, 0.5f});
        out.transform = readTransformField(L, tableIndex, "transform");

        if (out.cmd == "show") {
            lua_getfield(L, tableIndex, "drawInfo");
            out.drawInfo = readDrawInfoTable(L, lua_gettop(L));
            lua_pop(L, 1);
            if (out.drawInfo.id.empty()) {
                if (err) *err = "show 命令缺少有效的 drawInfo.id";
                return false;
            }
        } else if (out.cmd == "anim") {
            // 预设默认值与原作 animation.lua 对齐
            if (out.effect == "fadeOut") {
                out.from = luaGetNumberField(L, tableIndex, "from", 1.0);
                out.to = luaGetNumberField(L, tableIndex, "to", 0.0);
            } else if (out.effect == "rotate") {
                out.from = luaGetNumberField(L, tableIndex, "from", 0.0);
                out.to = luaGetNumberField(L, tableIndex, "to", 360.0);
            } else if (out.effect == "fadeIn") {
                out.from = luaGetNumberField(L, tableIndex, "from", 0.0);
                out.to = luaGetNumberField(L, tableIndex, "to", 1.0);
            }
            if (out.effect == "shake") {
                out.duration = luaGetNumberField(L, tableIndex, "duration", 0.2);
            }
        } else if (out.cmd == "menu") {
            lua_getfield(L, tableIndex, "options");
            if (lua_istable(L, -1)) {
                const size_t count = lua_rawlen(L, -1);
                for (size_t i = 1; i <= count; ++i) {
                    lua_rawgeti(L, -1, static_cast<lua_Integer>(i));
                    MenuOptionData opt;
                    opt.text = luaGetStringField(L, lua_gettop(L), "text", "");
                    opt.nextScript = luaGetStringField(L, lua_gettop(L), "nextScript", "");
                    lua_pop(L, 1);
                    out.options.push_back(std::move(opt));
                }
            }
            lua_pop(L, 1);
            if (out.options.empty()) {
                if (err) *err = "menu 命令 options 为空";
                return false;
            }
        }
        return true;
    }

    std::string popLuaError(lua_State* L) {
        const char* msg = lua_tostring(L, -1);
        std::string s = msg != nullptr ? msg : "(unknown lua error)";
        lua_pop(L, 1);
        return s;
    }
}

namespace vn {

    bool loadVnScriptsFromLuaFiles(lua_State* L,
                                   const std::vector<std::string>& files,
                                   const std::string& scriptDir,
                                   VnScriptMap& outScripts,
                                   std::string* errorMessage) {
        if (L == nullptr) {
            if (errorMessage) *errorMessage = "lua_State 为空";
            return false;
        }
        const int baseTop = lua_gettop(L);

        // 扩展 package.path 以便剧本文件 require("helpers") 找到纯数据构造函数
        const std::string setupPath =
            "package.path = '" + scriptDir + "/?.lua;" + scriptDir + "/?/init.lua;' .. package.path";
        if (luaL_loadstring(L, setupPath.c_str()) != LUA_OK || lua_pcall(L, 0, 0, 0) != LUA_OK) {
            if (errorMessage) *errorMessage = "设置 package.path 失败: " + popLuaError(L);
            lua_settop(L, baseTop);
            return false;
        }

        for (const auto& file : files) {
            if (luaL_loadfile(L, file.c_str()) != LUA_OK) {
                if (errorMessage) *errorMessage = "加载剧本文件失败 " + file + ": " + popLuaError(L);
                lua_settop(L, baseTop);
                return false;
            }
            if (lua_pcall(L, 0, 1, 0) != LUA_OK) {
                if (errorMessage) *errorMessage = "执行剧本文件失败 " + file + ": " + popLuaError(L);
                lua_settop(L, baseTop);
                return false;
            }
            if (!lua_istable(L, -1)) {
                if (errorMessage) *errorMessage = "剧本文件必须 return 一个脚本表: " + file;
                lua_settop(L, baseTop);
                return false;
            }

            const int scriptMapIndex = lua_absindex(L, -1);
            lua_pushnil(L);
            while (lua_next(L, scriptMapIndex) != 0) {
                // key 在 -2，value（步骤数组）在 -1
                std::string scriptName;
                if (lua_isstring(L, -2)) scriptName = lua_tostring(L, -2);
                if (!scriptName.empty() && lua_istable(L, -1)) {
                    std::vector<VnCommand> steps;
                    const size_t count = lua_rawlen(L, -1);
                    bool ok = true;
                    for (size_t i = 1; i <= count; ++i) {
                        lua_rawgeti(L, -1, static_cast<lua_Integer>(i));
                        VnCommand cmd;
                        std::string cmdErr;
                        if (!parseCommandTable(L, lua_gettop(L), cmd, &cmdErr)) {
                            if (errorMessage) {
                                *errorMessage = "剧本 " + scriptName + " 第 " + std::to_string(i) +
                                                " 步解析失败: " + cmdErr;
                            }
                            lua_pop(L, 1);
                            ok = false;
                            break;
                        }
                        lua_pop(L, 1);
                        steps.push_back(std::move(cmd));
                    }
                    if (!ok) {
                        lua_pop(L, 2); // value + key
                        lua_settop(L, baseTop);
                        return false;
                    }
                    outScripts[scriptName] = std::move(steps);
                }
                lua_pop(L, 1); // 弹出 value，保留 key 供下一次 lua_next
            }
            lua_pop(L, 1); // 弹出 scriptMap
        }

        lua_settop(L, baseTop);
        return true;
    }

} // namespace vn
