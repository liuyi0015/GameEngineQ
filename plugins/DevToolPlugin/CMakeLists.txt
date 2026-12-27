cmake_minimum_required(VERSION 4.0)
project("DevToolPlugin")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 开发辅助插件（纯代码 + 平台截屏实现，无第三方 FetchContent 依赖）：
# - F5 热重载：按键触发宿主注册的回调，异常安全兜底并弹提示
# - F8 打点反馈：截取窗口画面 + 记录坐标/朝向/提示与附近 ECS 命名实体到 feedback.txt / feedback.jsonl
file(GLOB_RECURSE DEVTOOL_PLUGIN_COMMON_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
)
# 先剔除平台实现，按平台显式挑选对应源文件（避免非 Windows 也编进 Win32 头文件）
list(FILTER DEVTOOL_PLUGIN_COMMON_SOURCES EXCLUDE REGEX "/platform/(win32/)?WindowCapture[^/]*\\.cpp$")

add_library(${PROJECT_NAME} SHARED ${DEVTOOL_PLUGIN_COMMON_SOURCES})

if(WIN32)
    target_sources(${PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/platform/win32/WindowCaptureWin32.cpp")
    target_link_libraries(${PROJECT_NAME} PRIVATE user32 gdi32)
else()
    target_sources(${PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/platform/WindowCaptureStub.cpp")
endif()

set_target_properties(${PROJECT_NAME} PROPERTIES
        PREFIX ""
        WINDOWS_EXPORT_ALL_SYMBOLS ON
)

target_include_directories(${PROJECT_NAME} PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(${PROJECT_NAME} PUBLIC GameEngineQ)
target_link_libraries(${PROJECT_NAME} PRIVATE SDL3_image::SDL3_image)

if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /utf-8)
endif()

if(BUILD_TESTING)
    add_executable(DevToolPluginTests
            tests/DevToolTests.cpp
            "${CMAKE_SOURCE_DIR}/engine/tests/TestFramework.cpp"
            "${CMAKE_SOURCE_DIR}/engine/tests/TestMain.cpp"
    )
    target_include_directories(DevToolPluginTests PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/src"
            "${CMAKE_SOURCE_DIR}/engine/tests"
    )
    target_link_libraries(DevToolPluginTests PRIVATE DevToolPlugin GameEngineQ)

    if(MSVC)
        target_compile_options(DevToolPluginTests PRIVATE /utf-8)
    endif()

    add_test(NAME DevToolPlugin.unit COMMAND DevToolPluginTests)
    set_tests_properties(DevToolPlugin.unit PROPERTIES
            WORKING_DIRECTORY "$<TARGET_FILE_DIR:DevToolPluginTests>"
    )

    if(WIN32)
        add_custom_command(TARGET DevToolPluginTests POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_RUNTIME_DLLS:DevToolPluginTests>
                "$<TARGET_FILE_DIR:DevToolPluginTests>"
                COMMAND_EXPAND_LISTS
                VERBATIM
        )
    endif()
    if(MINGW)
        get_filename_component(DEVTOOL_TEST_MINGW_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
        foreach(runtime_library IN ITEMS libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)
            if(EXISTS "${DEVTOOL_TEST_MINGW_BIN}/${runtime_library}")
                add_custom_command(TARGET DevToolPluginTests POST_BUILD
                        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${DEVTOOL_TEST_MINGW_BIN}/${runtime_library}"
                        "$<TARGET_FILE_DIR:DevToolPluginTests>" VERBATIM
                )
            endif()
        endforeach()
    endif()
endif()
