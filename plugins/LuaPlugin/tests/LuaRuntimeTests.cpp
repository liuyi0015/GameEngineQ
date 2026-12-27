#include "TestFramework.h"

#include <fstream>
#include <string>

#include "LuaRuntime.h"

namespace {
    std::string writeTempScript(const std::string& name, const std::string& content) {
        const std::string path = "lua_plugin_test_" + name + ".lua";
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        if (!out) {
            return "";
        }
        out << content;
        return path;
    }
}

TEST_CASE("lua/runtime opens standard libraries") {
    auto& lua = LuaRuntime::getInstance();
    std::string error;
    CHECK_TRUE(lua.open(&error));
    CHECK_TRUE(lua.isOpen());

    std::string probeError;
    CHECK_TRUE(lua.doString("local ok = type(require) == 'function' and type(string.format) == 'function'\nassert(ok)", &probeError));
}

TEST_CASE("lua/runtime executes a string") {
    auto& lua = LuaRuntime::getInstance();
    CHECK_TRUE(lua.open());

    std::string error;
    CHECK_TRUE(lua.doString("answer_from_string = 1 + 1", &error));

    lua_State* L = lua.state();
    lua_getglobal(L, "answer_from_string");
    CHECK_EQ(static_cast<int>(lua_tointeger(L, -1)), 2);
    lua_pop(L, 1);
}

TEST_CASE("lua/runtime reports syntax errors instead of crashing") {
    auto& lua = LuaRuntime::getInstance();
    CHECK_TRUE(lua.open());

    std::string error;
    CHECK_FALSE(lua.doString("this is not valid lua !!!", &error));
    CHECK_FALSE(error.empty());
}

TEST_CASE("lua/runtime executes a file") {
    auto& lua = LuaRuntime::getInstance();
    CHECK_TRUE(lua.open());

    const std::string path = writeTempScript("file_exec", "answer_from_file = 42\n");
    CHECK_FALSE(path.empty());

    std::string error;
    CHECK_TRUE(lua.doFile(path, &error));

    lua_State* L = lua.state();
    lua_getglobal(L, "answer_from_file");
    CHECK_EQ(static_cast<int>(lua_tointeger(L, -1)), 42);
    lua_pop(L, 1);
}

TEST_CASE("lua/runtime calls a global function") {
    auto& lua = LuaRuntime::getInstance();
    CHECK_TRUE(lua.open());

    std::string error;
    CHECK_TRUE(lua.doString("calls = 0\nfunction on_boot() calls = calls + 1 end", &error));
    CHECK_TRUE(lua.callGlobal("on_boot", &error));
    CHECK_TRUE(lua.callGlobal("on_boot", &error));

    lua_State* L = lua.state();
    lua_getglobal(L, "calls");
    CHECK_EQ(static_cast<int>(lua_tointeger(L, -1)), 2);
    lua_pop(L, 1);

    std::string missingError;
    CHECK_FALSE(lua.callGlobal("definitely_not_defined", &missingError));
    CHECK_FALSE(missingError.empty());
}

TEST_CASE("lua/runtime calls a script function with arguments and return value") {
    auto& lua = LuaRuntime::getInstance();
    CHECK_TRUE(lua.open());

    std::string error;
    CHECK_TRUE(lua.doString("function add(a, b) return a + b end", &error));

    lua_State* L = lua.state();
    lua_getglobal(L, "add");
    lua_pushinteger(L, 3);
    lua_pushinteger(L, 4);
    CHECK_EQ(lua_pcall(L, 2, 1, 0), LUA_OK);
    CHECK_EQ(static_cast<int>(lua_tointeger(L, -1)), 7);
    lua_pop(L, 1);
}

// 注意：LuaRuntime 是进程级单例，前面的用例可能已经定义了 on_boot / add 之类的全局符号，
// 所以这里用本用例自己的函数名 + 一个绝不可能存在的名字来验证“调用前后栈平衡”。
TEST_CASE("lua/runtime keeps stack balanced across calls") {
    auto& lua = LuaRuntime::getInstance();
    CHECK_TRUE(lua.open());

    lua_State* L = lua.state();
    const int base = lua_gettop(L);

    std::string error;
    CHECK_TRUE(lua.doString("balance_counter = 0\nfunction balance_on_call() balance_counter = balance_counter + 1 end", &error));
    CHECK_TRUE(lua.callGlobal("balance_on_call", &error));
    CHECK_FALSE(lua.callGlobal("__never_defined_balance_probe", &error));
    CHECK_FALSE(lua.doString("this is invalid lua code", &error));

    CHECK_EQ(lua_gettop(L), base);
}
