cmake_minimum_required(VERSION 4.0)
project("GameEngineQDemo")


set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

file(GLOB_RECURSE GAMEENGINE_DEMO_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
)

add_executable(${PROJECT_NAME} ${GAMEENGINE_DEMO_SOURCES})
if(WIN32)
    # 把图标作为 RT_GROUP_ICON 编进 exe：任务栏、Alt+Tab、资源管理器和 SDL 窗口类默认图标都会读取它。
    enable_language(RC)
    target_sources(${PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/app_icon.rc")
endif()
target_include_directories(${PROJECT_NAME} PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

# Demo 硬性依赖引擎、手柄桥接插件与动画插件；插件目标未生成时配置阶段直接报错，不做宏降级编译。
if(NOT TARGET MyJoystickBridgePlugin)
    message(FATAL_ERROR
            "GameEngineQDemo 依赖插件 MyJoystickBridgePlugin，但目标未生成。"
            "请在根 CMakeLists.txt 中通过 add_subdirectory(plugins/MyJoystickBridgePlugin) 添加它，并确认当前工具链提供 MyJoystickCore 导入库。")
endif()
if(NOT TARGET AnimationPlugin)
    message(FATAL_ERROR
            "GameEngineQDemo 依赖插件 AnimationPlugin，但目标未生成。"
            "请在根 CMakeLists.txt 中通过 add_subdirectory(plugins/AnimationPlugin) 添加它。")
endif()

target_link_libraries(${PROJECT_NAME} PRIVATE
        GameEngineQ
        MyJoystickBridgePlugin
        AnimationPlugin
)

# 开发期运行与打包都由本游戏自己的 CMakeLists 声明。
gameengine_dev_runtime(${PROJECT_NAME})
gameengine_package(${PROJECT_NAME} "${CMAKE_CURRENT_SOURCE_DIR}/assets")
