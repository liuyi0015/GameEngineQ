cmake_minimum_required(VERSION 4.0)
project("GameEngineQParent")

option(GAMEENGINE_BUILD_TESTING "Build GameEngineQ tests" ON)
option(GAMEENGINE_BUILD_DEMO "Build GameEngineQ demo application" ON)
option(GAMEENGINE_BUILD_PLUGINS "Build GameEngineQ plugins" ON)
# 默认动态库（与 Windows 现有配置一致；Linux 下静态库链入共享插件还需 PIC，统一走共享库最稳）
option(BUILD_SHARED_LIBS "Build shared libraries" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# 平台构建与部署模块：各平台的运行时库同步、打包差异集中在 cmake/platforms/<平台>/Runtime.cmake。
if(WIN32)
    include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/platforms/windows/Runtime.cmake")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/platforms/linux/Runtime.cmake")
else()
    message(FATAL_ERROR
            "当前平台 ${CMAKE_SYSTEM_NAME} 尚未提供运行时部署模块："
            "请在 cmake/platforms/ 下新增平台目录与 Runtime.cmake 并在此挂载。")
endif()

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

# 汇总插件贡献的外部运行时库路径（必须在插件目录 add_subdirectory 之后：插件配置时才设置对应变量；Windows Runtime 模块消费）。
set(GAMEENGINE_EXTRA_RUNTIME_DLLS "")
if(MY_JOYSTICK_CORE_RUNTIME_DLL)
    list(APPEND GAMEENGINE_EXTRA_RUNTIME_DLLS "${MY_JOYSTICK_CORE_RUNTIME_DLL}")
endif()

# 打包输出根目录（构建目录之外，可用 -DGAMEENGINE_PACKAGE_ROOT=... 或在 CLion CMake options 自定义）。
set(GAMEENGINE_PACKAGE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/package" CACHE PATH "游戏打包输出根目录")

# 单独的游戏打包功能：生成独立目标 <game>_Package（非 ALL，不影响日常编译）。
# 公共流程（exe / shader / assets）在这里；各平台运行库收集由平台 Runtime.cmake 的钩子补充。
function(gameengine_package game_target)
    set(pkg_asset_dir "${CMAKE_SOURCE_DIR}/${game_target}/assets")
    if(ARGC GREATER 1 AND NOT "${ARGV1}" STREQUAL "")
        set(pkg_asset_dir "${ARGV1}")
    endif()
    # 默认按 编译器ID/游戏目标名 分目录，避免 MSVC 与 MinGW 的库混在同一包里互相污染；可用第三个参数自定义输出目录。
    set(pkg_out_dir "${GAMEENGINE_PACKAGE_ROOT}/${CMAKE_CXX_COMPILER_ID}/${game_target}")
    if(ARGC GREATER 2 AND NOT "${ARGV2}" STREQUAL "")
        set(pkg_out_dir "${ARGV2}")
    endif()

    set(_pkg_cmds
            COMMAND ${CMAKE_COMMAND} -E make_directory "${pkg_out_dir}"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:${game_target}>
            "${pkg_out_dir}/$<TARGET_FILE_NAME:${game_target}>"
            COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_SOURCE_DIR}/engine/assets/shader"
            "${pkg_out_dir}/assets/shader"
    )
    # 平台运行库收集命令（Windows 追加 DLL，Linux 调脚本收集 .so）
    gameengine_platform_package_commands(_pkg_cmds ${game_target} ${pkg_out_dir})
    if(EXISTS "${pkg_asset_dir}")
        list(APPEND _pkg_cmds
                COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${pkg_asset_dir}"
                "${pkg_out_dir}/assets"
        )
    endif()

    add_custom_target(${game_target}_Package
            ${_pkg_cmds}
            COMMAND_EXPAND_LISTS
            VERBATIM
            COMMENT "Packaging ${game_target} -> ${pkg_out_dir}"
    )
    # 打包依赖游戏 exe 先链接完成；自定义目标命令引用 TARGET_FILE 等生成表达式，CMake 也会建立正确的目标级依赖。
    add_dependencies(${game_target}_Package ${game_target})

    # 平台附加打包步骤（如 MinGW 编译器运行库、外部插件 DLL）
    gameengine_platform_package_post(${game_target}_Package ${pkg_out_dir})
    message(STATUS "Package target: ${game_target}_Package -> ${pkg_out_dir}")
endfunction()

# 开发期运行支持：把游戏 exe 直接输出到构建根目录，公共部分同步 shader 和 assets；
# 运行库同步交给当前平台 Runtime.cmake（Windows 复制 DLL，Linux 靠 BUILD_RPATH 直接运行）。
# 注意平台钩子用 macro 实现，保证 POST_BUILD 挂在调用游戏目标的同一目录作用域。
macro(gameengine_dev_runtime game_target)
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

    gameengine_platform_dev_runtime(${game_target})
endmacro()



# 游戏放在引擎和插件之后添加，方便直接链接 GameEngineQ 与插件目标。
if(GAMEENGINE_BUILD_DEMO)
    add_subdirectory(demo)

    # 登记各游戏的打包目标（自定义输出目录时调用 gameengine_package(<目标> <assets目录> <输出目录>) 即可）。
    gameengine_package(GameEngineQDemo "${CMAKE_CURRENT_SOURCE_DIR}/demo/assets")
endif()

# 俄罗斯方块（独立于 demo 的游戏目标；游戏自己的 assets 目录建好或补充后可调整第二个参数）。
add_subdirectory(games/tetris)
gameengine_package(TetrisGame "${CMAKE_CURRENT_SOURCE_DIR}/games/tetris/assets")
