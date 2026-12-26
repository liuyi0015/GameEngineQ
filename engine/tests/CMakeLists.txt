file(GLOB_RECURSE GAMEENGINE_TEST_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
)

add_executable(GameEngineQTests ${GAMEENGINE_TEST_SOURCES})
target_link_libraries(GameEngineQTests PRIVATE GameEngineQ)
target_include_directories(GameEngineQTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")

if(MSVC)
    target_compile_options(GameEngineQTests PRIVATE /utf-8)
endif()

add_test(NAME GameEngineQ.unit COMMAND GameEngineQTests)
set_tests_properties(GameEngineQ.unit PROPERTIES
        WORKING_DIRECTORY "$<TARGET_FILE_DIR:GameEngineQTests>"
)

# 测试程序与 Demo 一样，需要引擎及第三方 DLL 才能启动（仅 Windows 复制 DLL；Linux 靠 BUILD_RPATH）。
if(WIN32)
    add_custom_command(TARGET GameEngineQTests POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_RUNTIME_DLLS:GameEngineQTests>
            $<TARGET_FILE_DIR:GameEngineQTests>
            COMMAND_EXPAND_LISTS
            VERBATIM
    )
endif()

if(MINGW)
    get_filename_component(GAMEENGINE_TEST_MINGW_BIN_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)
    foreach(runtime_library IN ITEMS libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)
        set(runtime_library_path "${GAMEENGINE_TEST_MINGW_BIN_DIR}/${runtime_library}")
        if(EXISTS "${runtime_library_path}")
            add_custom_command(TARGET GameEngineQTests POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${runtime_library_path}"
                    "$<TARGET_FILE_DIR:GameEngineQTests>"
                    VERBATIM
            )
        endif()
    endforeach()
endif()
