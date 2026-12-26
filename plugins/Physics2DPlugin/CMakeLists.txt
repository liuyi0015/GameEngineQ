cmake_minimum_required(VERSION 4.0)
project("Physics2DPlugin")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 模块自己缓存、声明与管理第三方依赖：源码缓存放在插件自己的 thirdparty/ 目录下。
set(GAMEENGINE_THIRDPARTY_DIR "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty")
include("${CMAKE_SOURCE_DIR}/cmake/DeclareThirdParty.cmake")
gameengine_declare_dependency(box2d box2d https://github.com/erincatto/box2d.git v3.1.1 NONE)
FetchContent_MakeAvailable(box2d)

file(GLOB_RECURSE PHYSICS2D_PLUGIN_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
)
add_library(${PROJECT_NAME} SHARED ${PHYSICS2D_PLUGIN_SOURCES})

set_target_properties(${PROJECT_NAME} PROPERTIES
        PREFIX ""
        WINDOWS_EXPORT_ALL_SYMBOLS ON
)

target_include_directories(${PROJECT_NAME} PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

# 组件与 System 头文件直接含 box2d 头，因此 box2d 以 PUBLIC 随插件传递给使用方。
target_link_libraries(${PROJECT_NAME} PUBLIC GameEngineQ box2d::box2d)

if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /utf-8)
endif()

# 插件自身的运行时依赖部署：构建插件目标本身就把第三方依赖 DLL（如 box2dd.dll）放到插件 DLL 旁边，
# 不依赖测试目标顺带拷贝；使用方 exe 再通过 gameengine_dev_runtime 收集插件及其传递依赖。
if(WIN32)
    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_RUNTIME_DLLS:${PROJECT_NAME}>
            "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
            COMMAND_EXPAND_LISTS VERBATIM
    )
endif()
if(MINGW)
    get_filename_component(P2D_PLUGIN_MINGW_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
    foreach(runtime_library IN ITEMS libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)
        if(EXISTS "${P2D_PLUGIN_MINGW_BIN}/${runtime_library}")
            add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${P2D_PLUGIN_MINGW_BIN}/${runtime_library}"
                    "$<TARGET_FILE_DIR:${PROJECT_NAME}>" VERBATIM
            )
        endif()
    endforeach()
endif()

if(BUILD_TESTING)
    add_executable(Physics2DPluginTests
            tests/Physics2DTests.cpp
            "${CMAKE_SOURCE_DIR}/engine/tests/TestFramework.cpp"
            "${CMAKE_SOURCE_DIR}/engine/tests/TestMain.cpp"
    )
    target_include_directories(Physics2DPluginTests PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/src"
            "${CMAKE_SOURCE_DIR}/engine/tests"
    )
    target_link_libraries(Physics2DPluginTests PRIVATE Physics2DPlugin GameEngineQ)
    if(MSVC)
        target_compile_options(Physics2DPluginTests PRIVATE /utf-8)
    endif()

    add_test(NAME Physics2DPlugin.unit COMMAND Physics2DPluginTests)
    set_tests_properties(Physics2DPlugin.unit PROPERTIES
            WORKING_DIRECTORY "$<TARGET_FILE_DIR:Physics2DPluginTests>"
    )
    if(WIN32)
        add_custom_command(TARGET Physics2DPluginTests POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_RUNTIME_DLLS:Physics2DPluginTests>
                "$<TARGET_FILE_DIR:Physics2DPluginTests>"
                COMMAND_EXPAND_LISTS VERBATIM
        )
    endif()
    if(MINGW)
        get_filename_component(P2D_TEST_MINGW_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
        foreach(runtime_library IN ITEMS libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)
            if(EXISTS "${P2D_TEST_MINGW_BIN}/${runtime_library}")
                add_custom_command(TARGET Physics2DPluginTests POST_BUILD
                        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${P2D_TEST_MINGW_BIN}/${runtime_library}"
                        "$<TARGET_FILE_DIR:Physics2DPluginTests>" VERBATIM
                )
            endif()
        endforeach()
    endif()
endif()
