cmake_minimum_required(VERSION 4.0)
project("MyJoystickBridgePlugin")
# 先解析当前工具链对应的外部核心库导入库与 DLL；不支持或文件不存在时只警告并跳过本插件，
# 绝不用 FATAL_ERROR 中断整个工程的配置（使用方通过 if(TARGET ...) 自行判断插件是否存在）。
set(MY_CORE_IMPLIB "")
set(MY_CORE_DLL "")
if(MSVC)
    set(MY_CORE_IMPLIB
            "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/MyJoystickCore/win-x64-vs/MyJoystickCore.lib")
    set(MY_CORE_DLL
            "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/MyJoystickCore/win-x64-vs/MyJoystickCore.dll")
elseif(MINGW)
    # 预留位置：放入 MinGW 版 MyJoystickCore 文件后，本插件会自动恢复启用。
    set(MY_CORE_IMPLIB
            "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/MyJoystickCore/win-x64-mingw/libMyJoystickCore.dll.a")
    set(MY_CORE_DLL
            "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/MyJoystickCore/win-x64-mingw/MyJoystickCore.dll")
endif()

if(NOT MY_CORE_IMPLIB OR NOT EXISTS "${MY_CORE_IMPLIB}")
    message(WARNING
            "MyJoystickBridgePlugin: 当前工具链(${CMAKE_CXX_COMPILER_ID})无支持或缺少 MyJoystickCore 导入库"
            "（${MY_CORE_IMPLIB}），已跳过此插件，其余工程目标继续正常配置。")
    return()
endif()

file(GLOB_RECURSE MYJOYSTICK_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
)
# 明确构建共享库插件，保证 CMake 定义 MyJoystickBridgePlugin_EXPORTS 供头文件导出宏使用。
add_library(${PROJECT_NAME} SHARED ${MYJOYSTICK_SOURCES})

target_include_directories(${PROJECT_NAME}
        #公开头文件 MyJoystickBridge.h 与 JoystickEvent（供 EventBus 订阅方 any_cast）都需要这两个目录
        PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/MyJoystickCore/include"
)

# 链接核心库导入库与引擎（EventBus、SDL3）；两者对使用方都只通过头文件/动态库符号暴露。
target_link_libraries(${PROJECT_NAME} PRIVATE
        "${MY_CORE_IMPLIB}"
        GameEngineQ
)

# 自己的插件 DLL 输出目录，避免带 lib 前缀。
# GAMEENGINE_EXTRA_RUNTIME_DLLS：声明 CMake 无法从导入库自动推导的外部运行时 DLL，
# 凡链接本插件或被游戏声明为运行时插件的目标，部署/打包时都会自动带上它。
set_target_properties(${PROJECT_NAME} PROPERTIES
        PREFIX ""
        RUNTIME_OUTPUT_DIRECTORY
        "${CMAKE_CURRENT_SOURCE_DIR}/Binaries/${CMAKE_CXX_COMPILER_ID}/$<CONFIG>"
        LIBRARY_OUTPUT_DIRECTORY
        "${CMAKE_CURRENT_SOURCE_DIR}/Binaries/${CMAKE_CXX_COMPILER_ID}/$<CONFIG>"
        ARCHIVE_OUTPUT_DIRECTORY
        "${CMAKE_CURRENT_BINARY_DIR}/lib"
        GAMEENGINE_EXTRA_RUNTIME_DLLS "${MY_CORE_DLL}"
)

# .dll 是运行时要加载的库，链接完插件后复制到插件 DLL 旁边。
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${MY_CORE_DLL}"
        "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
        VERBATIM
)
if (MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /utf-8)
endif()
