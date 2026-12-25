cmake_minimum_required(VERSION 4.0)
project("GameEngineQDemo")


set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

file(GLOB_RECURSE GAMEENGINE_DEMO_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
)

add_library(${PROJECT_NAME} STATIC ${GAMEENGINE_DEMO_SOURCES})
target_include_directories(${PROJECT_NAME} PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

# 链接所有依赖（动态）
target_link_libraries(${PROJECT_NAME} PUBLIC
        GameEngineQ
)
