cmake_minimum_required(VERSION 4.0)
project("GameEngineQDemo")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

file(GLOB_RECURSE GAMEENGINE_DEMO_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
)

add_executable(${PROJECT_NAME} ${GAMEENGINE_DEMO_SOURCES})
#?
target_include_directories(${PROJECT_NAME} PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
add_subdirectory(engine)
# 链接所有依赖（动态）
target_link_libraries(${PROJECT_NAME} PUBLIC
        GameEngineQ
)

#自动复制dll
add_custom_command(TARGET GameEngineQDemo POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_RUNTIME_DLLS:GameEngineQDemo>
        $<TARGET_FILE_DIR:GameEngineQDemo>

        COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/copy/"
        "$<TARGET_FILE_DIR:GameEngineQDemo>"
        COMMAND_EXPAND_LISTS
        VERBATIM
)
if(MINGW)

    # 静态链接 libstdc++ 和 libgcc，避免运行时缺少 DLL，MINGW/GCC编译后经常要这个库
    target_link_options(${PROJECT_NAME} PRIVATE
            -static-libstdc++ -static-libgcc
    )


endif()
if(MSVC)
    target_compile_options(GameEngineQDemo PRIVATE /utf-8)
endif()