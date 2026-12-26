cmake_minimum_required(VERSION 4.0)
project("SoftRenderPlugin")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

file(GLOB_RECURSE SOFTRENDER_PLUGIN_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
)

# 独立共享库插件：软件光栅化器与离屏调试渲染（CPU 执行 C++ shader，不依赖 GPU 设备）。
add_library(${PROJECT_NAME} SHARED ${SOFTRENDER_PLUGIN_SOURCES})

set_target_properties(${PROJECT_NAME} PROPERTIES
        PREFIX ""
        WINDOWS_EXPORT_ALL_SYMBOLS ON
)

# 头文件保持原有目录前缀（ecs/systems/soft-render-blueprint/...、renderer/soft-render/...），
# 链接方 include 路径不变；插件 DLL 直接输出到构建根目录与 GameEngineQ 库同处。
target_include_directories(${PROJECT_NAME} PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(${PROJECT_NAME} PUBLIC GameEngineQ)

if(WIN32)
    set_target_properties(${PROJECT_NAME} PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    )
else()
    set_target_properties(${PROJECT_NAME} PROPERTIES
            LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    )
endif()

if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /utf-8)
endif()

if(BUILD_TESTING)
    add_executable(SoftRenderPluginTests
            tests/SoftRenderPipelineTests.cpp
            tests/ColorBufferSaveTests.cpp
            "${CMAKE_SOURCE_DIR}/engine/tests/TestFramework.cpp"
            "${CMAKE_SOURCE_DIR}/engine/tests/TestMain.cpp"
    )
    target_include_directories(SoftRenderPluginTests PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/src"
            "${CMAKE_SOURCE_DIR}/engine/tests"
    )
    target_link_libraries(SoftRenderPluginTests PRIVATE SoftRenderPlugin GameEngineQ)

    if(MSVC)
        target_compile_options(SoftRenderPluginTests PRIVATE /utf-8)
    endif()

    add_test(NAME SoftRenderPlugin.unit COMMAND SoftRenderPluginTests)
    set_tests_properties(SoftRenderPlugin.unit PROPERTIES
            WORKING_DIRECTORY "$<TARGET_FILE_DIR:SoftRenderPluginTests>"
    )

    if(WIN32)
        add_custom_command(TARGET SoftRenderPluginTests POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_RUNTIME_DLLS:SoftRenderPluginTests>
                "$<TARGET_FILE_DIR:SoftRenderPluginTests>"
                COMMAND_EXPAND_LISTS
                VERBATIM
        )
    endif()
    if(MINGW)
        get_filename_component(SOFT_TEST_MINGW_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
        foreach(runtime_library IN ITEMS libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)
            if(EXISTS "${SOFT_TEST_MINGW_BIN}/${runtime_library}")
                add_custom_command(TARGET SoftRenderPluginTests POST_BUILD
                        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${SOFT_TEST_MINGW_BIN}/${runtime_library}"
                        "$<TARGET_FILE_DIR:SoftRenderPluginTests>"
                        VERBATIM
                )
            endif()
        endforeach()
    endif()
endif()
