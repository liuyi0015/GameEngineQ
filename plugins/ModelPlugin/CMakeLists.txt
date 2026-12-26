cmake_minimum_required(VERSION 4.0)
project("ModelPlugin")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(GAMEENGINE_THIRDPARTY_DIR "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty")
include("${CMAKE_SOURCE_DIR}/cmake/DeclareThirdParty.cmake")
gameengine_declare_dependency(tinyobjloader tinyobjloader https://github.com/tinyobjloader/tinyobjloader.git release NONE)
FetchContent_MakeAvailable(tinyobjloader)

# tinyobjloader_c 在 MSVC 下默认不导出符号，需显式开启自动导出供插件内部链接。
if(MSVC AND TARGET tinyobjloader_c)
    set_target_properties(tinyobjloader_c PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
endif()

file(GLOB_RECURSE MODEL_PLUGIN_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
)
add_library(${PROJECT_NAME} SHARED ${MODEL_PLUGIN_SOURCES})

set_target_properties(${PROJECT_NAME} PROPERTIES
        PREFIX ""
        WINDOWS_EXPORT_ALL_SYMBOLS ON
)

target_include_directories(${PROJECT_NAME} PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

# tinyobj 只在 .cpp 内部使用（PRIVATE），公开头文件只含标准 C++ 与 glm 类型。
target_link_libraries(${PROJECT_NAME} PRIVATE tinyobjloader_c)
target_link_libraries(${PROJECT_NAME} PUBLIC GameEngineQ glm::glm)

if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /utf-8)
endif()

# 插件目标自身同步第三方依赖 DLL（tinyobjloader_c.dll）到插件 DLL 所在目录。
if(WIN32)
    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_RUNTIME_DLLS:${PROJECT_NAME}>
            "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
            COMMAND_EXPAND_LISTS VERBATIM
    )
endif()
if(MINGW)
    get_filename_component(MODEL_PLUGIN_MINGW_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
    foreach(runtime_library IN ITEMS libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)
        if(EXISTS "${MODEL_PLUGIN_MINGW_BIN}/${runtime_library}")
            add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${MODEL_PLUGIN_MINGW_BIN}/${runtime_library}"
                    "$<TARGET_FILE_DIR:${PROJECT_NAME}>" VERBATIM
            )
        endif()
    endforeach()
endif()

if(BUILD_TESTING)
    add_executable(ModelPluginTests
            tests/ModelLoaderTests.cpp
            "${CMAKE_SOURCE_DIR}/engine/tests/TestFramework.cpp"
            "${CMAKE_SOURCE_DIR}/engine/tests/TestMain.cpp"
    )
    target_include_directories(ModelPluginTests PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/src"
            "${CMAKE_SOURCE_DIR}/engine/tests"
    )
    target_link_libraries(ModelPluginTests PRIVATE ModelPlugin GameEngineQ)
    if(MSVC)
        target_compile_options(ModelPluginTests PRIVATE /utf-8)
    endif()

    add_test(NAME ModelPlugin.unit COMMAND ModelPluginTests)
    set_tests_properties(ModelPlugin.unit PROPERTIES
            WORKING_DIRECTORY "$<TARGET_FILE_DIR:ModelPluginTests>"
    )
    if(WIN32)
        add_custom_command(TARGET ModelPluginTests POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_RUNTIME_DLLS:ModelPluginTests>
                "$<TARGET_FILE_DIR:ModelPluginTests>"
                COMMAND_EXPAND_LISTS VERBATIM
        )
    endif()
    if(MINGW)
        get_filename_component(MODEL_TEST_MINGW_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
        foreach(runtime_library IN ITEMS libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)
            if(EXISTS "${MODEL_TEST_MINGW_BIN}/${runtime_library}")
                add_custom_command(TARGET ModelPluginTests POST_BUILD
                        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${MODEL_TEST_MINGW_BIN}/${runtime_library}"
                        "$<TARGET_FILE_DIR:ModelPluginTests>" VERBATIM
                )
            endif()
        endforeach()
    endif()
endif()
