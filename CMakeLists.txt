cmake_minimum_required(VERSION 4.0)
project("GameEngineQParent")

option(GAMEENGINE_BUILD_TESTING "Build GameEngineQ tests" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(GAMEENGINE_BUILD_TESTING)
    enable_testing()
endif()

add_subdirectory(engine)
add_subdirectory(demo)
add_executable(${PROJECT_NAME} main.cpp)
target_link_libraries(${PROJECT_NAME} PRIVATE GameEngineQDemo)

# 加载插件目录
file(GLOB plugin_candidates
        LIST_DIRECTORIES true
        CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/plugins/*"
)
list(SORT plugin_candidates)

foreach(plugin_dir IN LISTS plugin_candidates)
    if(IS_DIRECTORY "${plugin_dir}" AND
            EXISTS "${plugin_dir}/CMakeLists.txt")
        get_filename_component(plugin_name "${plugin_dir}" NAME)

        add_subdirectory(
                "${plugin_dir}"
                "${CMAKE_CURRENT_BINARY_DIR}/plugins/${plugin_name}"
        )
    endif()
endforeach()

# Demo 代码使用 texture/、font/、sound/；引擎渲染代码使用 shaders/。
# 在每次构建时同步，单独修改资产也能生效。
add_custom_target(GameEngineQRuntimeAssets ALL
        COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/demo/assets"
        "$<TARGET_FILE_DIR:${PROJECT_NAME}>/assets"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/engine/assets/shader"
        "$<TARGET_FILE_DIR:${PROJECT_NAME}>/assets/shader"
        VERBATIM
)
add_dependencies(GameEngineQRuntimeAssets ${PROJECT_NAME})

# 自动复制运行时 DLL；仅在资产或 DLL 内容变化时替换文件。
add_custom_target(GameEngineQRuntimeDlls ALL
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_RUNTIME_DLLS:${PROJECT_NAME}>
        "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
        COMMAND_EXPAND_LISTS
        VERBATIM
)
add_dependencies(GameEngineQRuntimeDlls ${PROJECT_NAME})

if(MINGW)
    # exe 与引擎 DLL 必须共用同一套 C++ 运行库，不能一边静态、一边动态。
    # CMake 不会把编译器自身的运行库列入 TARGET_RUNTIME_DLLS，因此从当前编译器目录复制。
    get_filename_component(GAMEENGINE_MINGW_BIN_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)
    foreach(runtime_library IN ITEMS libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)
        set(runtime_library_path "${GAMEENGINE_MINGW_BIN_DIR}/${runtime_library}")
        if(EXISTS "${runtime_library_path}")
            add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${runtime_library_path}"
                    "$<TARGET_FILE_DIR:GameEngineQParent>"
                    VERBATIM
            )
        endif()
    endforeach()
endif()
if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /utf-8)
endif()