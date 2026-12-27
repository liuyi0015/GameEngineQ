cmake_minimum_required(VERSION 4.0)
project("LuaPlugin")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# -----------------------------------------------------------------------------
# Lua 5.4.2（静态库，源码随插件自带，不联网）
# 排除 lua.c / luac.c / onelua.c：它们各自带 main()，只用于独立解释器。
# -----------------------------------------------------------------------------
set(LUA_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/lua-5.4.2")
file(GLOB LUA_SOURCES CONFIGURE_DEPENDS "${LUA_SRC_DIR}/*.c")
list(REMOVE_ITEM LUA_SOURCES
        "${LUA_SRC_DIR}/lua.c"
        "${LUA_SRC_DIR}/luac.c"
        "${LUA_SRC_DIR}/onelua.c"
)
add_library(lua54 STATIC ${LUA_SOURCES})
target_include_directories(lua54 PUBLIC "${LUA_SRC_DIR}")
if(UNIX)
    target_link_libraries(lua54 PUBLIC m dl)
endif()
if(MSVC)
    target_compile_options(lua54 PRIVATE /utf-8)
endif()

# -----------------------------------------------------------------------------
# LuaPlugin：面向“剧本脚本”的 Lua 宿主（只用 Lua 原生 C API，不引入 sol2）
# -----------------------------------------------------------------------------
file(GLOB_RECURSE LUA_PLUGIN_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
)
add_library(${PROJECT_NAME} SHARED ${LUA_PLUGIN_SOURCES})

set_target_properties(${PROJECT_NAME} PROPERTIES
        PREFIX ""
        WINDOWS_EXPORT_ALL_SYMBOLS ON
)

target_include_directories(${PROJECT_NAME} PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(${PROJECT_NAME} PUBLIC
        GameEngineQ
        lua54
)

if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /utf-8)
endif()

# Windows：把插件依赖的运行时 DLL 同步到插件输出目录（与其它插件一致）。
if(WIN32)
    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_RUNTIME_DLLS:${PROJECT_NAME}>
            "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
            COMMAND_EXPAND_LISTS VERBATIM
    )
endif()
if(MINGW)
    get_filename_component(LUA_PLUGIN_MINGW_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
    foreach(runtime_library IN ITEMS libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)
        if(EXISTS "${LUA_PLUGIN_MINGW_BIN}/${runtime_library}")
            add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${LUA_PLUGIN_MINGW_BIN}/${runtime_library}"
                    "$<TARGET_FILE_DIR:${PROJECT_NAME}>" VERBATIM
            )
        endif()
    endforeach()
endif()

# -----------------------------------------------------------------------------
# 单元测试：复用引擎自带 TestFramework，不依赖窗口/GPU/音频
# -----------------------------------------------------------------------------
if(BUILD_TESTING)
    add_executable(LuaPluginTests
            tests/LuaRuntimeTests.cpp
            "${CMAKE_SOURCE_DIR}/engine/tests/TestFramework.cpp"
            "${CMAKE_SOURCE_DIR}/engine/tests/TestMain.cpp"
    )
    target_include_directories(LuaPluginTests PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/src"
            "${CMAKE_SOURCE_DIR}/engine/tests"
    )
    target_link_libraries(LuaPluginTests PRIVATE LuaPlugin GameEngineQ)
    if(MSVC)
        target_compile_options(LuaPluginTests PRIVATE /utf-8)
    endif()

    add_test(NAME LuaPlugin.unit COMMAND LuaPluginTests)
    set_tests_properties(LuaPlugin.unit PROPERTIES
            WORKING_DIRECTORY "$<TARGET_FILE_DIR:LuaPluginTests>"
    )
    if(WIN32)
        add_custom_command(TARGET LuaPluginTests POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_RUNTIME_DLLS:LuaPluginTests>
                "$<TARGET_FILE_DIR:LuaPluginTests>"
                COMMAND_EXPAND_LISTS VERBATIM
        )
    endif()
endif()
