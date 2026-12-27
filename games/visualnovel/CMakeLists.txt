cmake_minimum_required(VERSION 4.0)
project("VisualNovelGame")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 框架/运行时全部 C++，只有剧本在 Lua；所有画面统一用 ECS 实体构造，经 SdlGpuRenderSystem 渲染。
add_executable(${PROJECT_NAME}
        src/main.cpp
        src/VnApplication.cpp
        src/VnUiController.cpp
        src/core/Json.cpp
        src/core/VnStateJson.cpp
        src/core/VnScriptLoader.cpp
        src/core/VnRuntime.cpp
        src/render/VnResourceStore.cpp
        src/render/VnEntityFactory.cpp
)
target_include_directories(${PROJECT_NAME} PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /utf-8)
endif()

if(NOT TARGET LuaPlugin)
    message(FATAL_ERROR
            "VisualNovelGame 依赖插件 LuaPlugin，请在根 CMakeLists.txt 添加 add_subdirectory(plugins/LuaPlugin)")
endif()
if(NOT TARGET SoftRenderPlugin)
    message(FATAL_ERROR
            "VisualNovelGame 依赖插件 SoftRenderPlugin（用于存档缩略图离屏实体渲染），"
            "请在根 CMakeLists.txt 添加 add_subdirectory(plugins/SoftRenderPlugin)")
endif()
if(NOT TARGET UiPlugin)
    message(FATAL_ERROR
            "VisualNovelGame 依赖插件 UiPlugin（按钮/滚动容器交互），"
            "请在根 CMakeLists.txt 添加 add_subdirectory(plugins/UiPlugin)")
endif()
if(NOT TARGET AnimationPlugin)
    message(FATAL_ERROR
            "VisualNovelGame 依赖插件 AnimationPlugin（复用缓动曲线函数），"
            "请在根 CMakeLists.txt 添加 add_subdirectory(plugins/AnimationPlugin)")
endif()

target_link_libraries(${PROJECT_NAME} PRIVATE
        GameEngineQ
        LuaPlugin
        SoftRenderPlugin
        UiPlugin
        AnimationPlugin
)

gameengine_dev_runtime(${PROJECT_NAME} "${CMAKE_CURRENT_SOURCE_DIR}/assets")
gameengine_package(${PROJECT_NAME} "${CMAKE_CURRENT_SOURCE_DIR}/assets")

# 核心与运行时单元测试（无窗口、无 GPU，覆盖 JSON/剧本解析/推进/回滚/存档/离屏实体缩略图）
if(BUILD_TESTING)
    add_executable(VisualNovelCoreTests
            tests/VnCoreTests.cpp
            src/core/Json.cpp
            src/core/VnStateJson.cpp
            src/core/VnScriptLoader.cpp
            src/core/VnRuntime.cpp
            src/render/VnResourceStore.cpp
            src/render/VnEntityFactory.cpp
            "${CMAKE_SOURCE_DIR}/engine/tests/TestFramework.cpp"
            "${CMAKE_SOURCE_DIR}/engine/tests/TestMain.cpp"
    )
    target_include_directories(VisualNovelCoreTests PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/src"
            "${CMAKE_SOURCE_DIR}/engine/tests"
    )
    target_link_libraries(VisualNovelCoreTests PRIVATE
            GameEngineQ
            LuaPlugin
            SoftRenderPlugin
            UiPlugin
            AnimationPlugin
    )
    # 保证先构建游戏目标，使其 gameengine_dev_runtime 把 assets/scripts 与 assets/fonts 同步到构建根目录供测试读取
    add_dependencies(VisualNovelCoreTests ${PROJECT_NAME})
    if(MSVC)
        target_compile_options(VisualNovelCoreTests PRIVATE /utf-8)
    endif()

    add_test(NAME VisualNovelGame.unit COMMAND VisualNovelCoreTests)
    set_tests_properties(VisualNovelGame.unit PROPERTIES
            WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
    )
    if(WIN32)
        add_custom_command(TARGET VisualNovelCoreTests POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_RUNTIME_DLLS:VisualNovelCoreTests>
                "$<TARGET_FILE_DIR:VisualNovelCoreTests>"
                COMMAND_EXPAND_LISTS VERBATIM
        )
    endif()
    if(MINGW)
        get_filename_component(VN_TEST_MINGW_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
        foreach(runtime_library IN ITEMS libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)
            if(EXISTS "${VN_TEST_MINGW_BIN}/${runtime_library}")
                add_custom_command(TARGET VisualNovelCoreTests POST_BUILD
                        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${VN_TEST_MINGW_BIN}/${runtime_library}"
                        "$<TARGET_FILE_DIR:VisualNovelCoreTests>" VERBATIM
                )
            endif()
        endforeach()
    endif()
endif()
