#include "LuaRuntime.h"

LuaRuntime& LuaRuntime::getInstance() {
    static LuaRuntime instance;
    return instance;
}

LuaRuntime::~LuaRuntime() {
    close();
}

void LuaRuntime::close() {
    if (L != nullptr) {
        lua_close(L);
        L = nullptr;
    }
    opened = false;
}

std::string LuaRuntime::popErrorMessage() {
    const char* message = lua_tostring(L, -1);
    std::string text = message != nullptr ? message : "(unknown lua error)";
    lua_pop(L, 1);
    return text;
}

bool LuaRuntime::open(std::string* errorMessage) {
    if (opened) {
        return true;
    }
    L = luaL_newstate();
    if (L == nullptr) {
        if (errorMessage != nullptr) {
            *errorMessage = "luaL_newstate failed (out of memory?)";
        }
        return false;
    }
    luaL_openlibs(L);
    opened = true;
    return true;
}

bool LuaRuntime::doFile(const std::string& path, std::string* errorMessage) {
    if (!opened && !open(errorMessage)) {
        return false;
    }
    if (luaL_loadfile(L, path.c_str()) != LUA_OK) {
        if (errorMessage != nullptr) {
            *errorMessage = popErrorMessage();
        } else {
            lua_pop(L, 1);
        }
        return false;
    }
    if (lua_pcall(L, 0, LUA_MULTRET, 0) != LUA_OK) {
        if (errorMessage != nullptr) {
            *errorMessage = popErrorMessage();
        } else {
            lua_pop(L, 1);
        }
        return false;
    }
    lua_settop(L, 0);
    return true;
}

bool LuaRuntime::doString(const std::string& code, std::string* errorMessage) {
    if (!opened && !open(errorMessage)) {
        return false;
    }
    if (luaL_loadstring(L, code.c_str()) != LUA_OK) {
        if (errorMessage != nullptr) {
            *errorMessage = popErrorMessage();
        } else {
            lua_pop(L, 1);
        }
        return false;
    }
    if (lua_pcall(L, 0, LUA_MULTRET, 0) != LUA_OK) {
        if (errorMessage != nullptr) {
            *errorMessage = popErrorMessage();
        } else {
            lua_pop(L, 1);
        }
        return false;
    }
    lua_settop(L, 0);
    return true;
}

bool LuaRuntime::callGlobal(const std::string& functionName, std::string* errorMessage) {
    if (!opened && !open(errorMessage)) {
        return false;
    }
    const int base = lua_gettop(L);
    lua_getglobal(L, functionName.c_str());
    if (!lua_isfunction(L, -1)) {
        lua_settop(L, base);
        if (errorMessage != nullptr) {
            *errorMessage = "Lua global function not found: " + functionName;
        }
        return false;
    }
    if (lua_pcall(L, 0, 0, 0) != LUA_OK) {
        if (errorMessage != nullptr) {
            *errorMessage = popErrorMessage();
        } else {
            lua_pop(L, 1);
        }
        return false;
    }
    lua_settop(L, base);
    return true;
}
