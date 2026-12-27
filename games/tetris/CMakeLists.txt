cmake_minimum_required(VERSION 4.0)
project("TetrisGame")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(${PROJECT_NAME}
        src/main.cpp
        src/TetrisApplication.cpp
        src/core/TetrisCore.cpp
        src/core/BattleJudge.cpp
        src/core/KeyBindings.cpp
)
target_include_directories(${PROJECT_NAME} PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /utf-8)
endif()

if(WIN32)
    # 暂复用仓库已有的 1.ico 作为 exe 内嵌图标（后续有独立图标可替换路径）。
    enable_language(RC)
    target_sources(${PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/app_icon.rc")
endif()

# 链接引擎、动画插件（TweenComp/TweenSystem 纯数据补间）与 UI 插件（UiButtonComp/UiSystem 按钮交互）。
# 根 CMakeLists 需显式 add_subdirectory 这两个插件，缺失时报错不静默降级。
if(NOT TARGET AnimationPlugin)
    message(FATAL_ERROR "TetrisGame 需要 AnimationPlugin 目标，请在根 CMakeLists.txt 中保留 add_subdirectory(plugins/AnimationPlugin)")
endif()
if(NOT TARGET UiPlugin)
    message(FATAL_ERROR "TetrisGame 需要 UiPlugin 目标，请在根 CMakeLists.txt 中添加 add_subdirectory(plugins/UiPlugin)")
endif()
target_link_libraries(${PROJECT_NAME} PRIVATE GameEngineQ AnimationPlugin UiPlugin)

# 开发期直接输出到构建根目录并同步 DLL/着色器；打包目标 TetrisGame_Package 由本文件声明。
gameengine_dev_runtime(${PROJECT_NAME} "${CMAKE_CURRENT_SOURCE_DIR}/assets")
gameengine_package(${PROJECT_NAME} "${CMAKE_CURRENT_SOURCE_DIR}/assets")

# 纯规则核心测试：只编译标准库代码，不链接引擎或 SDL 动态库。
if(BUILD_TESTING)
    add_executable(TetrisCoreTests
            tests/TetrisCoreTests.cpp
            src/core/TetrisCore.cpp
            src/core/BattleJudge.cpp
            src/core/KeyBindings.cpp
            "${CMAKE_SOURCE_DIR}/engine/tests/TestFramework.cpp"
            "${CMAKE_SOURCE_DIR}/engine/tests/TestMain.cpp"
    )
    target_include_directories(TetrisCoreTests PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/src"
            "${CMAKE_SOURCE_DIR}/engine/tests"
    )
    if(MSVC)
        target_compile_options(TetrisCoreTests PRIVATE /utf-8)
    endif()

    add_test(NAME TetrisGame.core COMMAND TetrisCoreTests)
    set_tests_properties(TetrisGame.core PROPERTIES
            WORKING_DIRECTORY "$<TARGET_FILE_DIR:TetrisCoreTests>"
    )
endif()
