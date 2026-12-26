cmake_minimum_required(VERSION 4.0)
project("GameEngineQParent")

option(GAMEENGINE_BUILD_TESTING "Build GameEngineQ tests" ON)
option(GAMEENGINE_BUILD_DEMO "Build GameEngineQ demo application" ON)
option(GAMEENGINE_BUILD_PLUGINS "Build GameEngineQ plugins" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(GAMEENGINE_BUILD_TESTING)
    enable_testing()
endif()

add_subdirectory(engine)
# 加载插件目录（可用 -DGAMEENGINE_BUILD_PLUGINS=OFF 整体关闭）
if(GAMEENGINE_BUILD_PLUGINS)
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
endif()

# 打包输出根目录（构建目录之外，可用 -DGAMEENGINE_PACKAGE_ROOT=... 或在 CLion CMake options 自定义）。
set(GAMEENGINE_PACKAGE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/package" CACHE PATH "游戏打包输出根目录")

# 汇总各插件贡献的外部运行时 DLL（未构建某插件时对应变量为空，自动跳过）。
set(GAMEENGINE_EXTRA_RUNTIME_DLLS "")
if(MY_JOYSTICK_CORE_RUNTIME_DLL)
    list(APPEND GAMEENGINE_EXTRA_RUNTIME_DLLS "${MY_JOYSTICK_CORE_RUNTIME_DLL}")
endif()

# 单独的游戏打包功能：生成独立目标 <game>_Package（非 ALL，不影响日常编译）。
# 构建并收集 exe、全部运行库 DLL、引擎 shader 与游戏自身 assets，输出到干净的分发包目录。
# 目录内容只有 exe / *.dll / assets/，可直接整目录拷贝或压缩分发运行。
function(gameengine_package game_target)
    set(pkg_asset_dir "${CMAKE_SOURCE_DIR}/${game_target}/assets")
    if(ARGC GREATER 1 AND NOT "${ARGV1}" STREQUAL "")
        set(pkg_asset_dir "${ARGV1}")
    endif()
    # 默认按 编译器ID/游戏目标名 分目录，避免 MSVC 与 MinGW 的 DLL 混在同一包里互相污染；可用第二个参数自定义输出目录。
    set(pkg_out_dir "${GAMEENGINE_PACKAGE_ROOT}/${CMAKE_CXX_COMPILER_ID}/${game_target}")
    if(ARGC GREATER 2 AND NOT "${ARGV2}" STREQUAL "")
        set(pkg_out_dir "${ARGV2}")
    endif()

    set(_pkg_cmds
            COMMAND ${CMAKE_COMMAND} -E make_directory "${pkg_out_dir}"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:${game_target}>
            "${pkg_out_dir}/$<TARGET_FILE_NAME:${game_target}>"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_RUNTIME_DLLS:${game_target}>
            "${pkg_out_dir}"
            COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_SOURCE_DIR}/engine/assets/shader"
            "${pkg_out_dir}/assets/shader"
            COMMAND_EXPAND_LISTS
    )
    if(EXISTS "${pkg_asset_dir}")
        list(APPEND _pkg_cmds
                COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${pkg_asset_dir}"
                "${pkg_out_dir}/assets"
        )
    endif()

    add_custom_target(${game_target}_Package
            ${_pkg_cmds}
            VERBATIM
            COMMENT "Packaging ${game_target} -> ${pkg_out_dir}"
    )
    # 打包依赖游戏 exe 先链接完成；自定义目标命令引用 TARGET_FILE 等生成表达式，CMake 也会建立正确的目标级依赖。
    add_dependencies(${game_target}_Package ${game_target})

    # 外部核心库 DLL（如 MyJoystickCore.dll）存在才单独复制
    foreach(extra_dll IN LISTS GAMEENGINE_EXTRA_RUNTIME_DLLS)
        if(EXISTS "${extra_dll}")
            add_custom_command(TARGET ${game_target}_Package POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${extra_dll}"
                    "${pkg_out_dir}"
                    VERBATIM
            )
        endif()
    endforeach()

    # MinGW 编译器自带的 C++ 运行库（不在 TARGET_RUNTIME_DLLS 里），同样只在 MinGW 打包时复制
    if(MINGW)
        get_filename_component(pkg_mingw_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
        foreach(runtime_library IN ITEMS libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)
            if(EXISTS "${pkg_mingw_bin}/${runtime_library}")
                add_custom_command(TARGET ${game_target}_Package POST_BUILD
                        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${pkg_mingw_bin}/${runtime_library}"
                        "${pkg_out_dir}"
                        VERBATIM
                )
            endif()
        endforeach()
    endif()
    message(STATUS "Package target: ${game_target}_Package -> ${pkg_out_dir}")
endfunction()

# 开发期运行支持：把游戏 exe 直接输出到构建根目录（与历史布局一致），并在每次链接后把运行时 DLL 和 assets 同步到 exe 旁边。
# 逻辑集中在根目录函数；由游戏 CMakeLists 以一行调用（CMake 要求 POST_BUILD 必须在目标创建目录挂载）。
function(gameengine_dev_runtime game_target)
    set_target_properties(${game_target} PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    )
    set(game_asset_dir "${CMAKE_CURRENT_SOURCE_DIR}/assets")
    if(ARGC GREATER 1 AND NOT "${ARGV1}" STREQUAL "")
        set(game_asset_dir "${ARGV1}")
    endif()

    add_custom_command(TARGET ${game_target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_SOURCE_DIR}/engine/assets/shader"
            "$<TARGET_FILE_DIR:${game_target}>/assets/shader"
            VERBATIM
    )
    if(EXISTS "${game_asset_dir}")
        add_custom_command(TARGET ${game_target} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${game_asset_dir}"
                "$<TARGET_FILE_DIR:${game_target}>/assets"
                VERBATIM
        )
    endif()
    add_custom_command(TARGET ${game_target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_RUNTIME_DLLS:${game_target}>
            "$<TARGET_FILE_DIR:${game_target}>"
            COMMAND_EXPAND_LISTS
            VERBATIM
    )
    foreach(extra_dll IN LISTS GAMEENGINE_EXTRA_RUNTIME_DLLS)
        if(EXISTS "${extra_dll}")
            add_custom_command(TARGET ${game_target} POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${extra_dll}"
                    "$<TARGET_FILE_DIR:${game_target}>"
                    VERBATIM
            )
        endif()
    endforeach()
    if(MINGW)
        get_filename_component(dev_mingw_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
        foreach(runtime_library IN ITEMS libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)
            if(EXISTS "${dev_mingw_bin}/${runtime_library}")
                add_custom_command(TARGET ${game_target} POST_BUILD
                        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${dev_mingw_bin}/${runtime_library}"
                        "$<TARGET_FILE_DIR:${game_target}>"
                        VERBATIM
                )
            endif()
        endforeach()
    endif()
endfunction()



# 游戏放在引擎和插件之后添加，方便直接链接 GameEngineQ 与插件目标。
if(GAMEENGINE_BUILD_DEMO)
    add_subdirectory(demo)

    # 登记各游戏的打包目标（自定义输出目录时调用 gameengine_package(<目标> <assets目录> <输出目录>) 即可）。
    gameengine_package(GameEngineQDemo "${CMAKE_CURRENT_SOURCE_DIR}/demo/assets")
endif()

# 俄罗斯方块（独立于 demo 的游戏目标；游戏自己的 assets 目录建好或补充后可调整第二个参数）。
add_subdirectory(games/tetris)
gameengine_package(TetrisGame "${CMAKE_CURRENT_SOURCE_DIR}/games/tetris/assets")
