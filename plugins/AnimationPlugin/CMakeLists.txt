cmake_minimum_required(VERSION 4.0)
project("AnimationPlugin")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

file(GLOB_RECURSE ANIMATION_PLUGIN_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
)

# 独立共享库插件；核心 GameEngineQ 不再内置 anim 源码。
add_library(${PROJECT_NAME} SHARED ${ANIMATION_PLUGIN_SOURCES})

set_target_properties(${PROJECT_NAME} PROPERTIES
        PREFIX ""
        WINDOWS_EXPORT_ALL_SYMBOLS ON
)

# src 作为公开头文件目录暴露给链接方（使用方直接 #include "AnimationSystem.h"）。
target_include_directories(${PROJECT_NAME} PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

# 通过引擎公开依赖继承 ecs 头文件路径、SDL3 与 SDL_image 等依赖。
target_link_libraries(${PROJECT_NAME} PUBLIC GameEngineQ)

if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /utf-8)
endif()

# 插件自带单元测试（与核心测试各自独立，测试随模块走）
if(BUILD_TESTING)
    add_executable(AnimationPluginTests
            tests/AnimationClipTests.cpp
            tests/FrameTimelineTests.cpp
            tests/EasingTimelineTests.cpp
            tests/TweenTests.cpp
            "${CMAKE_SOURCE_DIR}/engine/tests/TestFramework.cpp"
            "${CMAKE_SOURCE_DIR}/engine/tests/TestMain.cpp"
    )
    target_include_directories(AnimationPluginTests PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/src"
            "${CMAKE_SOURCE_DIR}/engine/tests"
    )
    target_link_libraries(AnimationPluginTests PRIVATE AnimationPlugin GameEngineQ)

    if(MSVC)
        target_compile_options(AnimationPluginTests PRIVATE /utf-8)
    endif()

    add_test(NAME AnimationPlugin.unit COMMAND AnimationPluginTests)
    set_tests_properties(AnimationPlugin.unit PROPERTIES
            WORKING_DIRECTORY "$<TARGET_FILE_DIR:AnimationPluginTests>"
    )

    if(WIN32)
        add_custom_command(TARGET AnimationPluginTests POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_RUNTIME_DLLS:AnimationPluginTests>
                "$<TARGET_FILE_DIR:AnimationPluginTests>"
                COMMAND_EXPAND_LISTS
                VERBATIM
        )
    endif()
    if(MINGW)
        get_filename_component(ANIM_TEST_MINGW_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
        foreach(runtime_library IN ITEMS libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)
            if(EXISTS "${ANIM_TEST_MINGW_BIN}/${runtime_library}")
                add_custom_command(TARGET AnimationPluginTests POST_BUILD
                        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${ANIM_TEST_MINGW_BIN}/${runtime_library}"
                        "$<TARGET_FILE_DIR:AnimationPluginTests>"
                        VERBATIM
                )
            endif()
        endforeach()
    endif()
endif()
