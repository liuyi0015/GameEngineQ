cmake_minimum_required(VERSION 4.0)
project("GameEngineQParent")

# 默认动态库（与 Windows 现有配置一致；Linux 下静态库链入共享插件还需 PIC，统一走共享库最稳）。
option(BUILD_SHARED_LIBS "Build shared libraries" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# 标准 CTest 支持（BUILD_TESTING 为标准开关，默认 ON）。
include(CTest)

# 平台运行时部署/打包差异集中在 cmake/platforms/<平台>/Runtime.cmake。
if(WIN32)
    include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/platforms/windows/Runtime.cmake")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/platforms/linux/Runtime.cmake")
else()
    message(FATAL_ERROR
            "当前平台 ${CMAKE_SYSTEM_NAME} 尚未提供运行时部署模块："
            "请在 cmake/platforms/ 下新增平台目录与 Runtime.cmake 并在此挂载。")
endif()

# 汇总目标直接链接的依赖目标所自报的外部运行时 DLL（读取目标属性 GAMEENGINE_EXTRA_RUNTIME_DLLS）。
function(gameengine_collect_extra_runtime_dlls out_var game_target)
    set(_extra_dlls "")
    get_target_property(_game_links ${game_target} LINK_LIBRARIES)
    if(_game_links)
        foreach(_src IN LISTS _game_links)
            if(TARGET ${_src})
                get_target_property(_dlls ${_src} GAMEENGINE_EXTRA_RUNTIME_DLLS)
                if(_dlls)
                    list(APPEND _extra_dlls ${_dlls})
                endif()
            endif()
        endforeach()
    endif()
    if(_extra_dlls)
        list(REMOVE_DUPLICATES _extra_dlls)
    endif()
    set(${out_var} "${_extra_dlls}" PARENT_SCOPE)
endfunction()

# 打包功能：在游戏自己的 CMakeLists.txt 中调用 gameengine_package(<目标> <assets目录> [自定义输出目录])。
# 生成非 ALL 的 <目标>_Package 目标，默认输出到 <源码根>/package/<编译器ID>/<目标名>。
function(gameengine_package game_target)
    set(pkg_asset_dir "")
    if(ARGC GREATER 1 AND NOT "${ARGV1}" STREQUAL "")
        set(pkg_asset_dir "${ARGV1}")
    endif()
    set(pkg_out_dir "${CMAKE_SOURCE_DIR}/package/${CMAKE_CXX_COMPILER_ID}/${game_target}")
    if(ARGC GREATER 2 AND NOT "${ARGV2}" STREQUAL "")
        set(pkg_out_dir "${ARGV2}")
    endif()

    set(_pkg_cmds
            COMMAND ${CMAKE_COMMAND} -E make_directory "${pkg_out_dir}"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:${game_target}>
            "${pkg_out_dir}/$<TARGET_FILE_NAME:${game_target}>"
            # 先清旧 shader 输出目录再拷纯 .spv，避免已删除/改名的旧 .spv 在打包目录残留（游戏自带 assets 在下方追加拷贝）
            COMMAND ${CMAKE_COMMAND} -E rm -rf "${pkg_out_dir}/assets/shader"
            COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_BINARY_DIR}/shader_spv"
            "${pkg_out_dir}/assets/shader"
    )
    # 平台运行库收集命令（Windows 追加 DLL，Linux 调脚本收集 .so）。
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
    add_dependencies(${game_target}_Package ${game_target})

    # 平台附加打包步骤（如 MinGW 编译器运行库、游戏链接依赖自报的外部 DLL）。
    gameengine_collect_extra_runtime_dlls(GAMEENGINE_EXTRA_RUNTIME_DLLS ${game_target})
    gameengine_platform_package_post(${game_target}_Package ${pkg_out_dir})
endfunction()

# 开发期运行支持：游戏在自己的 CMakeLists.txt 中调用 gameengine_dev_runtime(<目标> [assets目录])。
# 把 exe 输出到构建根目录并同步 shader/assets 与平台运行库。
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

    gameengine_collect_extra_runtime_dlls(GAMEENGINE_EXTRA_RUNTIME_DLLS ${game_target})
    gameengine_platform_dev_runtime(${game_target})
endmacro()


# 子目录直接写在这里：要哪个插件/游戏就保留哪行，不要哪行就删掉或注释，用户自己改 CMakeLists。
add_subdirectory(engine)
add_subdirectory(editor)

add_subdirectory(plugins/AnimationPlugin)
add_subdirectory(plugins/Particle3DPlugin)
add_subdirectory(plugins/ModelPlugin)
add_subdirectory(plugins/Physics2DPlugin)
add_subdirectory(plugins/Physics3DPlugin)
add_subdirectory(plugins/SoftRenderPlugin)
add_subdirectory(plugins/RayTracePlugin)
add_subdirectory(plugins/LuaPlugin)
add_subdirectory(plugins/UiPlugin)
add_subdirectory(plugins/DevToolPlugin)
add_subdirectory(plugins/MyJoystickBridgePlugin)

add_subdirectory(games/demo)
add_subdirectory(games/visualnovel)
add_subdirectory(games/tetris)
add_subdirectory(games/cityblock)
add_subdirectory(games/riverworld)
add_subdirectory(games/femlab)
