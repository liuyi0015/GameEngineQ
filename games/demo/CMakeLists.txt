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
    target_sources(${PROJECT_NAME} PRIVATE "app_icon.rc")
endif()
target_include_directories(${PROJECT_NAME} PRIVATE
        "src"
)

# Demo 硬性依赖引擎与动画插件；插件目标未生成时配置阶段直接报错，不做宏降级编译。
if(NOT TARGET AnimationPlugin)
    message(FATAL_ERROR
            "GameEngineQDemo 依赖插件 AnimationPlugin，但目标未生成。"
            "请在根 CMakeLists.txt 中通过 add_subdirectory(plugins/AnimationPlugin) 添加它。")
endif()

if(NOT TARGET ModelPlugin)
    message(FATAL_ERROR
            "GameEngineQDemo 依赖插件 ModelPlugin，但目标未生成。"
            "请在根 CMakeLists.txt 中通过 add_subdirectory(plugins/ModelPlugin) 添加它。")
endif()

if(NOT TARGET Physics3DPlugin)
    message(FATAL_ERROR
            "GameEngineQDemo 依赖插件 Physics3DPlugin，但目标未生成。"
            "请在根 CMakeLists.txt 中通过 add_subdirectory(plugins/Physics3DPlugin) 添加它。")
endif()

if(NOT TARGET RayTracePlugin)
    message(FATAL_ERROR
            "GameEngineQDemo 依赖插件 RayTracePlugin，但目标未生成。"
            "请在根 CMakeLists.txt 中通过 add_subdirectory(plugins/RayTracePlugin) 添加它。")
endif()

if(NOT TARGET MyJoystickBridgePlugin)
    message(FATAL_ERROR
            "GameEngineQDemo 依赖插件 MyJoystickBridgePlugin，但目标未生成。"
            "请在根 CMakeLists.txt 中通过 add_subdirectory(plugins/MyJoystickBridgePlugin) 添加它。")
endif()

target_link_libraries(${PROJECT_NAME} PRIVATE
        GameEngineQ
        AnimationPlugin
        ModelPlugin
        Physics3DPlugin
        SoftRenderPlugin
        RayTracePlugin
        MyJoystickBridgePlugin
)

# 开发期运行与打包都由本游戏自己的 CMakeLists 声明。
gameengine_dev_runtime(${PROJECT_NAME})
gameengine_package(${PROJECT_NAME} "assets")
