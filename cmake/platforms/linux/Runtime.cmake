# Linux 平台构建与部署配置（由根 CMakeLists.txt 自动 include）。
# 与 Windows 约定相同的三钩子接口（macro）：
#   - gameengine_platform_dev_runtime(game_target)
#   - gameengine_platform_package_commands(var target out_dir)
#   - gameengine_platform_package_post(pkg_target out_dir)
# 本文件被根 CMake include 时直接执行全局链接/RPATH 配置，并定义三个平台钩子。

# 开发期直接运行：可执行文件与 libGameEngineQ.so 同在构建根目录。
# $ORIGIN 让 exe 优先在同目录找 libGameEngineQ.so；其余 _deps 下第三方 .so 路径由 CMake 自动追加到 BUILD_RPATH。
set(CMAKE_BUILD_RPATH_USE_ORIGIN ON)
set(CMAKE_BUILD_RPATH "$ORIGIN")

# 固定记录本文件所在目录（include 顶层求值一次）；macro 在游戏子目录展开时不能用 CMAKE_CURRENT_SOURCE_DIR。
set(GAMEENGINE_LINUX_PLATFORM_DIR "${CMAKE_CURRENT_LIST_DIR}")

macro(gameengine_platform_dev_runtime game_target)
    # Linux 构建期无需 POST_BUILD 复制 .so：可执行文件靠 BUILD_RPATH（$ORIGIN + _deps 路径）直接运行。
endmacro()

macro(gameengine_platform_package_commands var_name target_name out_dir)
    # 打包：TARGET_RUNTIME_DLLS 在 ELF 平台不可用，改用 CMake 原生 file(GET_RUNTIME_DEPENDENCIES)
    # 收集非系统 .so 依赖与 libGameEngineQ.so（含版本符号链接）到包目录。
    # 包内运行依赖开发期已写入 BUILD_RPATH 的 $ORIGIN 优先命中同目录库。
    list(APPEND ${var_name}
            COMMAND ${CMAKE_COMMAND}
            -DTARGET_FILE=$<TARGET_FILE:${target_name}>
            -DDEST=${out_dir}
            -DSEARCH_ROOT=${CMAKE_BINARY_DIR}
            -P "${GAMEENGINE_LINUX_PLATFORM_DIR}/CollectRuntimeDeps.cmake"
    )
endmacro()

macro(gameengine_platform_package_post pkg_target out_dir)
    # Linux 平台附加步骤暂为空；第三方 .so 已由 CollectRuntimeDeps.cmake 收集。
endmacro()
