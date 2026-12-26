cmake_minimum_required(VERSION 4.0)
project("TetrisGame")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(${PROJECT_NAME}
        src/main.cpp
        src/TetrisApplication.cpp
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

# 只链接引擎（不依赖 demo 场景或其他插件）。
target_link_libraries(${PROJECT_NAME} PRIVATE GameEngineQ)

# 开发期直接输出到构建根目录并同步 DLL/着色器；打包目标 TetrisGame_Package 由本文件声明。
gameengine_dev_runtime(${PROJECT_NAME} "${CMAKE_CURRENT_SOURCE_DIR}/assets")
gameengine_package(${PROJECT_NAME} "${CMAKE_CURRENT_SOURCE_DIR}/assets")
