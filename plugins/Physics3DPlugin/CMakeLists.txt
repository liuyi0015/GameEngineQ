cmake_minimum_required(VERSION 4.0)
project("Physics3DPlugin")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(GAMEENGINE_THIRDPARTY_DIR "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty")
include("${CMAKE_SOURCE_DIR}/cmake/DeclareThirdParty.cmake")
gameengine_declare_dependency(box3d box3d https://github.com/erincatto/box3d.git v0.1.0 NONE)
FetchContent_MakeAvailable(box3d)

file(GLOB_RECURSE PHYSICS3D_PLUGIN_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
)
add_library(${PROJECT_NAME} SHARED ${PHYSICS3D_PLUGIN_SOURCES})

set_target_properties(${PROJECT_NAME} PROPERTIES
        PREFIX ""
        WINDOWS_EXPORT_ALL_SYMBOLS ON
)

target_include_directories(${PROJECT_NAME} PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(${PROJECT_NAME} PUBLIC GameEngineQ box3d::box3d)

if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /utf-8)
endif()

# 插件目标自身同步第三方依赖 DLL（如 box3dd.dll）到插件 DLL 所在目录。
if(WIN32)
    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_RUNTIME_DLLS:${PROJECT_NAME}>
            "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
            COMMAND_EXPAND_LISTS VERBATIM
    )
endif()
if(MINGW)
    get_filename_component(P3D_PLUGIN_MINGW_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
    foreach(runtime_library IN ITEMS libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)
        if(EXISTS "${P3D_PLUGIN_MINGW_BIN}/${runtime_library}")
            add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${P3D_PLUGIN_MINGW_BIN}/${runtime_library}"
                    "$<TARGET_FILE_DIR:${PROJECT_NAME}>" VERBATIM
            )
        endif()
    endforeach()
endif()

if(BUILD_TESTING)
    add_executable(Physics3DPluginTests
            tests/Physics3DTests.cpp
            "${CMAKE_SOURCE_DIR}/engine/tests/TestFramework.cpp"
            "${CMAKE_SOURCE_DIR}/engine/tests/TestMain.cpp"
    )
    target_include_directories(Physics3DPluginTests PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/src"
            "${CMAKE_SOURCE_DIR}/engine/tests"
    )
    target_link_libraries(Physics3DPluginTests PRIVATE Physics3DPlugin GameEngineQ)
    if(MSVC)
        target_compile_options(Physics3DPluginTests PRIVATE /utf-8)
    endif()

    add_test(NAME Physics3DPlugin.unit COMMAND Physics3DPluginTests)
    set_tests_properties(Physics3DPlugin.unit PROPERTIES
            WORKING_DIRECTORY "$<TARGET_FILE_DIR:Physics3DPluginTests>"
    )
    if(WIN32)
        add_custom_command(TARGET Physics3DPluginTests POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_RUNTIME_DLLS:Physics3DPluginTests>
                "$<TARGET_FILE_DIR:Physics3DPluginTests>"
                COMMAND_EXPAND_LISTS VERBATIM
        )
    endif()
    if(MINGW)
        get_filename_component(P3D_TEST_MINGW_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
        foreach(runtime_library IN ITEMS libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)
            if(EXISTS "${P3D_TEST_MINGW_BIN}/${runtime_library}")
                add_custom_command(TARGET Physics3DPluginTests POST_BUILD
                        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${P3D_TEST_MINGW_BIN}/${runtime_library}"
                        "$<TARGET_FILE_DIR:Physics3DPluginTests>" VERBATIM
                )
            endif()
        endforeach()
    endif()
endif()
