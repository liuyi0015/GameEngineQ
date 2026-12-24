cmake_minimum_required(VERSION 4.0)
project("GameEngineQDemo")

option(GAMEENGINE_BUILD_TESTING "Build GameEngineQ tests" ON)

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
if(GAMEENGINE_BUILD_TESTING)
    enable_testing()
    add_subdirectory(tests)
endif()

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
    # exe 与引擎 DLL 必须共用同一套 C++ 运行库，不能一边静态、一边动态。
    # CMake 不会把编译器自身的运行库列入 TARGET_RUNTIME_DLLS，因此从当前编译器目录复制。
    get_filename_component(GAMEENGINE_MINGW_BIN_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)
    foreach(runtime_library IN ITEMS libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)
        set(runtime_library_path "${GAMEENGINE_MINGW_BIN_DIR}/${runtime_library}")
        if(EXISTS "${runtime_library_path}")
            add_custom_command(TARGET GameEngineQDemo POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${runtime_library_path}"
                    "$<TARGET_FILE_DIR:GameEngineQDemo>"
                    VERBATIM
            )
        endif()
    endforeach()
endif()
if(MSVC)
    target_compile_options(GameEngineQDemo PRIVATE /utf-8)
endif()