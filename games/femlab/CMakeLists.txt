cmake_minimum_required(VERSION 4.0)
project("FemLab")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(${PROJECT_NAME}
        src/main.cpp
        src/FemLabApplication.cpp
        src/fem/FemSolver.cpp
)
target_include_directories(${PROJECT_NAME} PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

if(NOT TARGET SoftRenderPlugin)
    message(FATAL_ERROR "FemLab 需要 SoftRenderPlugin，请在根 CMakeLists.txt 保留 add_subdirectory(plugins/SoftRenderPlugin)")
endif()

target_link_libraries(${PROJECT_NAME} PRIVATE GameEngineQ SoftRenderPlugin)

if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /utf-8)
endif()

gameengine_dev_runtime(${PROJECT_NAME} "${CMAKE_CURRENT_SOURCE_DIR}/assets")
gameengine_package(${PROJECT_NAME} "${CMAKE_CURRENT_SOURCE_DIR}/assets")

# 纯数值入口：只依赖 GLM 与标准库，不初始化 SDL，也不链接软渲染。
add_executable(FemLabCheck
        src/check_main.cpp
        src/fem/FemCheck.cpp
        src/fem/FemSolver.cpp
)
target_include_directories(FemLabCheck PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_SOURCE_DIR}/engine/thirdparty/glm"
)
set_target_properties(FemLabCheck PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
if(MSVC)
    target_compile_options(FemLabCheck PRIVATE /utf-8)
endif()
