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

# 链接引擎；手柄桥接插件存在才链接并开启宏，否则以无插件配置编译（兼容不支持当前工具链被跳过的插件）。
target_link_libraries(${PROJECT_NAME} PRIVATE
        GameEngineQ
)

if(TARGET MyJoystickBridgePlugin)
    target_link_libraries(${PROJECT_NAME} PRIVATE MyJoystickBridgePlugin)
    target_compile_definitions(${PROJECT_NAME} PRIVATE GAMEENGINE_HAS_JOYSTICK_BRIDGE=1)
else()
    message(WARNING "GameEngineQDemo: MyJoystickBridgePlugin 目标不存在（当前工具链未构建），Demo 将不带手柄桥接插件编译。")
    target_compile_definitions(${PROJECT_NAME} PRIVATE GAMEENGINE_HAS_JOYSTICK_BRIDGE=0)
endif()

# 开发期直接可运行：exe 输出到构建根目录并自动同步 DLL/assets（打包请用根 CMake 的 GameEngineQDemo_Package 目标）。
gameengine_dev_runtime(${PROJECT_NAME})
