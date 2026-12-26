# Windows 平台构建与部署配置（由根 CMakeLists.txt 自动 include）。
# 约定钩子（均为 macro，保证 add_custom_command(TARGET) 在目标所在目录作用域执行）：
#   - gameengine_platform_dev_runtime(game_target)      ：exe 链接后同步运行库到 exe 旁
#   - gameengine_platform_package_commands(var target out_dir)：往列表 var 追加打包命令
#   - gameengine_platform_package_post(pkg_target out_dir)    ：打包目标附加步骤（MinGW/外部 DLL）

# 注：GAMEENGINE_EXTRA_RUNTIME_DLLS 由根 CMakeLists.txt 在插件 add_subdirectory 之后汇总传入本模块钩子使用。
# MinGW 编译器自带 C++ 运行库（不在 TARGET_RUNTIME_DLLS 中），集中列在这里。
set(GAMEENGINE_MINGW_RUNTIME_NAMES libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)

macro(gameengine_platform_dev_runtime game_target)
    # 把 exe 依赖的全部 DLL 复制到 exe 旁边
    add_custom_command(TARGET ${game_target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_RUNTIME_DLLS:${game_target}>
            "$<TARGET_FILE_DIR:${game_target}>"
            COMMAND_EXPAND_LISTS
            VERBATIM
    )
    # 外部核心库 DLL（如手柄桥接插件的 MyJoystickCore.dll）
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
        foreach(runtime_library IN LISTS GAMEENGINE_MINGW_RUNTIME_NAMES)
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
endmacro()

macro(gameengine_platform_package_commands var_name target_name out_dir)
    list(APPEND ${var_name}
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_RUNTIME_DLLS:${target_name}>
            "${out_dir}"
    )
endmacro()

macro(gameengine_platform_package_post pkg_target out_dir)
    foreach(extra_dll IN LISTS GAMEENGINE_EXTRA_RUNTIME_DLLS)
        if(EXISTS "${extra_dll}")
            add_custom_command(TARGET ${pkg_target} POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${extra_dll}"
                    "${out_dir}"
                    VERBATIM
            )
        endif()
    endforeach()
    if(MINGW)
        get_filename_component(pkg_mingw_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
        foreach(runtime_library IN LISTS GAMEENGINE_MINGW_RUNTIME_NAMES)
            if(EXISTS "${pkg_mingw_bin}/${runtime_library}")
                add_custom_command(TARGET ${pkg_target} POST_BUILD
                        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${pkg_mingw_bin}/${runtime_library}"
                        "${out_dir}"
                        VERBATIM
                )
            endif()
        endforeach()
    endif()
endmacro()
