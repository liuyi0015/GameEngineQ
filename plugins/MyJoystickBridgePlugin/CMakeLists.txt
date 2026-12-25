cmake_minimum_required(VERSION 4.2)
project("MyJoystickBridgePlugin")
file(GLOB_RECURSE MYJOYSTICK_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
)
add_library(${PROJECT_NAME} ${MYJOYSTICK_SOURCES})

target_include_directories(${PROJECT_NAME}
        #自己用
        PRIVATE thirdparty/MyJoystickCore/include
        #别人用
        PUBLIC src/MyJoystickBridge.h
)
# 链接哪个工具链版本的外部导入库，以及运行时复制哪个 DLL。
if(MSVC)
    set(MY_CORE_IMPLIB
            "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/MyJoystickCore/win-x64-vs/MyJoystickCore.lib")
    set(MY_CORE_DLL
            "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/MyJoystickCore/win-x64-vs/MyJoystickCore.dll")
elseif(MINGW)
    # 这个路径只是给你预留的位置，目前目录里还没有这套 MinGW 文件。
    set(MY_CORE_IMPLIB
            "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/MyJoystickCore/win-x64-mingw/libMyJoystickCore.dll.a")
    set(MY_CORE_DLL
            "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/MyJoystickCore/win-x64-mingw/MyJoystickCore.dll")
endif()

if(NOT EXISTS "${MY_CORE_IMPLIB}")
    message(FATAL_ERROR
            "找不到当前工具链对应的 MyJoystickCore 导入库: ${MY_CORE_IMPLIB}")
endif()

# .lib / .dll.a 是链接用的导入库。
target_link_libraries(${PROJECT_NAME} PRIVATE
        "${MY_CORE_IMPLIB}"
)

# 自己的插件 DLL 输出目录，避免带 lib 前缀。
set_target_properties(${PROJECT_NAME} PROPERTIES
        PREFIX ""
        RUNTIME_OUTPUT_DIRECTORY
        "${CMAKE_CURRENT_SOURCE_DIR}/Binaries/${CMAKE_CXX_COMPILER_ID}/$<CONFIG>"
        LIBRARY_OUTPUT_DIRECTORY
        "${CMAKE_CURRENT_SOURCE_DIR}/Binaries/${CMAKE_CXX_COMPILER_ID}/$<CONFIG>"
        ARCHIVE_OUTPUT_DIRECTORY
        "${CMAKE_CURRENT_BINARY_DIR}/lib"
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