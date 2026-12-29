cmake_minimum_required(VERSION 4.0)
project("Particle3DPlugin")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(${PROJECT_NAME} SHARED
        src/Particle3DSystem.cpp
)
set_target_properties(${PROJECT_NAME} PROPERTIES
        PREFIX ""
        WINDOWS_EXPORT_ALL_SYMBOLS ON
)
target_include_directories(${PROJECT_NAME} PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
target_link_libraries(${PROJECT_NAME} PUBLIC GameEngineQ)
if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /utf-8)
endif()

if(BUILD_TESTING)
    add_executable(Particle3DPluginTests
            tests/Particle3DSystemTests.cpp
            "${CMAKE_SOURCE_DIR}/engine/tests/TestFramework.cpp"
            "${CMAKE_SOURCE_DIR}/engine/tests/TestMain.cpp"
    )
    target_include_directories(Particle3DPluginTests PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/src"
            "${CMAKE_SOURCE_DIR}/engine/tests"
    )
    target_link_libraries(Particle3DPluginTests PRIVATE Particle3DPlugin GameEngineQ)
    if(MSVC)
        target_compile_options(Particle3DPluginTests PRIVATE /utf-8)
    endif()
    add_test(NAME Particle3DPlugin.unit COMMAND Particle3DPluginTests)
    set_tests_properties(Particle3DPlugin.unit PROPERTIES
            WORKING_DIRECTORY "$<TARGET_FILE_DIR:Particle3DPluginTests>"
    )
    if(WIN32)
        add_custom_command(TARGET Particle3DPluginTests POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_RUNTIME_DLLS:Particle3DPluginTests>
                "$<TARGET_FILE_DIR:Particle3DPluginTests>"
                COMMAND_EXPAND_LISTS
                VERBATIM
        )
    endif()
    if(MINGW)
        get_filename_component(PARTICLE_TEST_MINGW_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
        foreach(runtime_library IN ITEMS libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)
            if(EXISTS "${PARTICLE_TEST_MINGW_BIN}/${runtime_library}")
                add_custom_command(TARGET Particle3DPluginTests POST_BUILD
                        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${PARTICLE_TEST_MINGW_BIN}/${runtime_library}"
                        "$<TARGET_FILE_DIR:Particle3DPluginTests>"
                        VERBATIM
                )
            endif()
        endforeach()
    endif()
endif()
