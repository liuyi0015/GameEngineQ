cmake_minimum_required(VERSION 4.0)
project("SceneTransformEditor")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Dear ImGui 官方仓库没有根 CMakeLists：只 populate 源码，再由编辑器目标显式登记所需后端。
include(FetchContent)
# 已下载到构建树时直接复用，避免 configure 再次访问网络。
if(EXISTS "${CMAKE_BINARY_DIR}/_deps/editor_imgui-src/imgui.h")
    set(FETCHCONTENT_SOURCE_DIR_EDITOR_IMGUI "${CMAKE_BINARY_DIR}/_deps/editor_imgui-src")
endif()
FetchContent_Declare(editor_imgui
        URL "https://codeload.github.com/ocornut/imgui/tar.gz/refs/tags/v1.91.9b"
        SOURCE_SUBDIR "_editor_no_root_cmake"
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(editor_imgui)

add_library(SceneTransformEditorImGui STATIC
        "${editor_imgui_SOURCE_DIR}/imgui.cpp"
        "${editor_imgui_SOURCE_DIR}/imgui_draw.cpp"
        "${editor_imgui_SOURCE_DIR}/imgui_tables.cpp"
        "${editor_imgui_SOURCE_DIR}/imgui_widgets.cpp"
        "${editor_imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp"
        "${editor_imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp"
        "${editor_imgui_SOURCE_DIR}/backends/imgui_impl_sdlgpu3.cpp"
)
target_include_directories(SceneTransformEditorImGui SYSTEM PUBLIC
        "${editor_imgui_SOURCE_DIR}"
        "${editor_imgui_SOURCE_DIR}/backends"
        "${editor_imgui_SOURCE_DIR}/misc/cpp"
)
target_link_libraries(SceneTransformEditorImGui PUBLIC SDL3::SDL3)
set_target_properties(SceneTransformEditorImGui PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_library(SceneTransformEditorCore STATIC
        src/EditorDocument.cpp
        src/EditorPicking.cpp
)
target_include_directories(SceneTransformEditorCore PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(SceneTransformEditorCore PUBLIC GameEngineQ)

add_executable(SceneTransformEditor
        src/main.cpp
        src/EditorApplication.cpp
        src/EditorGpuRenderer.cpp
        src/EditorPreview.cpp
)
target_link_libraries(SceneTransformEditor PRIVATE
        SceneTransformEditorCore
        SceneTransformEditorImGui
        GameEngineQ
)

gameengine_dev_runtime(SceneTransformEditor)

if(MSVC)
    target_compile_options(SceneTransformEditorImGui PRIVATE /utf-8)
    target_compile_options(SceneTransformEditorCore PRIVATE /utf-8)
    target_compile_options(SceneTransformEditor PRIVATE /utf-8)
endif()

if(BUILD_TESTING)
    add_executable(SceneTransformEditorCoreTests
            tests/EditorCoreTests.cpp
            "${CMAKE_SOURCE_DIR}/engine/tests/TestFramework.cpp"
            "${CMAKE_SOURCE_DIR}/engine/tests/TestMain.cpp"
    )
    target_include_directories(SceneTransformEditorCoreTests PRIVATE "${CMAKE_SOURCE_DIR}/engine/tests")
    target_link_libraries(SceneTransformEditorCoreTests PRIVATE SceneTransformEditorCore GameEngineQ)
    if(MSVC)
        target_compile_options(SceneTransformEditorCoreTests PRIVATE /utf-8)
    endif()

    add_test(NAME SceneTransformEditor.core COMMAND SceneTransformEditorCoreTests)
    set_tests_properties(SceneTransformEditor.core PROPERTIES
            WORKING_DIRECTORY "$<TARGET_FILE_DIR:SceneTransformEditorCoreTests>"
    )

    if(WIN32)
        add_custom_command(TARGET SceneTransformEditorCoreTests POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_RUNTIME_DLLS:SceneTransformEditorCoreTests>
                "$<TARGET_FILE_DIR:SceneTransformEditorCoreTests>"
                COMMAND_EXPAND_LISTS
                VERBATIM
        )
    endif()
    if(MINGW)
        get_filename_component(EDITOR_TEST_MINGW_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
        foreach(runtime_library IN ITEMS libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)
            if(EXISTS "${EDITOR_TEST_MINGW_BIN}/${runtime_library}")
                add_custom_command(TARGET SceneTransformEditorCoreTests POST_BUILD
                        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${EDITOR_TEST_MINGW_BIN}/${runtime_library}"
                        "$<TARGET_FILE_DIR:SceneTransformEditorCoreTests>"
                        VERBATIM
                )
            endif()
        endforeach()
    endif()
endif()
