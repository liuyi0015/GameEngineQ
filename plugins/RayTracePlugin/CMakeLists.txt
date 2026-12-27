cmake_minimum_required(VERSION 4.0)
project("RayTracePlugin")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Threads REQUIRED)

# 纯计算密集模块：本目录 Debug 构建关闭 MSVC 运行时检查（CMP0184 抽象属性 + 旧缓存变量双路径清理）
# 并以 /O2 优化（不改 _ITERATOR_DEBUG_LEVEL，保持 STL ABI 一致）
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_CHECKS ";")
    string(REGEX REPLACE "[/-]RTC1" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
    string(REGEX REPLACE "[/-]Ob0" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
    string(REGEX REPLACE "[/-]Od" "/O2" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
endif()

file(GLOB_RECURSE RAYTRACE_PLUGIN_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
)
add_library(${PROJECT_NAME} SHARED ${RAYTRACE_PLUGIN_SOURCES})

set_target_properties(${PROJECT_NAME} PROPERTIES
        PREFIX ""
        WINDOWS_EXPORT_ALL_SYMBOLS ON
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
)

target_include_directories(${PROJECT_NAME} PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
target_link_libraries(${PROJECT_NAME} PUBLIC GameEngineQ glm::glm Threads::Threads)

if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /utf-8)
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    target_compile_options(${PROJECT_NAME} PRIVATE -O2)
endif()

# 插件目标自身同步运行时 DLL 到插件 DLL 所在目录
if(WIN32)
    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_RUNTIME_DLLS:${PROJECT_NAME}>
            "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
            COMMAND_EXPAND_LISTS VERBATIM
    )
endif()
if(MINGW)
    get_filename_component(RT_PLUGIN_MINGW_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
    foreach(runtime_library IN ITEMS libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)
        if(EXISTS "${RT_PLUGIN_MINGW_BIN}/${runtime_library}")
            add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${RT_PLUGIN_MINGW_BIN}/${runtime_library}"
                    "$<TARGET_FILE_DIR:${PROJECT_NAME}>" VERBATIM
            )
        endif()
    endforeach()
endif()

if(BUILD_TESTING)
    add_executable(RayTracePluginTests
            tests/RayTraceTests.cpp
            "${CMAKE_SOURCE_DIR}/engine/tests/TestFramework.cpp"
            "${CMAKE_SOURCE_DIR}/engine/tests/TestMain.cpp"
    )
    target_include_directories(RayTracePluginTests PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/src"
            "${CMAKE_SOURCE_DIR}/engine/tests"
    )
    target_link_libraries(RayTracePluginTests PRIVATE RayTracePlugin GameEngineQ)
    if(MSVC)
        target_compile_options(RayTracePluginTests PRIVATE /utf-8)
    endif()

    add_test(NAME RayTracePlugin.unit COMMAND RayTracePluginTests)
    set_tests_properties(RayTracePlugin.unit PROPERTIES
            WORKING_DIRECTORY "$<TARGET_FILE_DIR:RayTracePluginTests>"
    )
    if(WIN32)
        add_custom_command(TARGET RayTracePluginTests POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_RUNTIME_DLLS:RayTracePluginTests>
                "$<TARGET_FILE_DIR:RayTracePluginTests>"
                COMMAND_EXPAND_LISTS VERBATIM
        )
    endif()
    if(MINGW)
        get_filename_component(RT_TEST_MINGW_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
        foreach(runtime_library IN ITEMS libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)
            if(EXISTS "${RT_TEST_MINGW_BIN}/${runtime_library}")
                add_custom_command(TARGET RayTracePluginTests POST_BUILD
                        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${RT_TEST_MINGW_BIN}/${runtime_library}"
                        "$<TARGET_FILE_DIR:RayTracePluginTests>" VERBATIM
                )
            endif()
        endforeach()
    endif()
endif()

