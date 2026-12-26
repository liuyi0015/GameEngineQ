# 用法（由根 CMake 的 <game>_Package 目标调用）：
# cmake -DTARGET_FILE=<可执行文件> -DDEST=<包输出目录> -DSEARCH_ROOT=<构建根目录> -P CollectRuntimeDeps.cmake
# 用 CMake 原生 file(GET_RUNTIME_DEPENDENCIES) 解析 ELF/Mach-O 依赖，跳过系统库，
# 并把 libGameEngineQ.so* 与第三方 .so（含版本符号链接）收集到包目录，保留包内 $ORIGIN 查找结构。

if(NOT TARGET_FILE OR NOT DEST OR NOT SEARCH_ROOT)
    message(FATAL_ERROR "CollectUnixRuntimeDeps: 缺少 TARGET_FILE / DEST / SEARCH_ROOT 参数")
endif()

file(MAKE_DIRECTORY "${DEST}")

# 1) 先把构建根目录的引擎共享库（libGameEngineQ.so 及其版本链）复制进包目录
file(GLOB _engine_libs LIST_DIRECTORIES false "${SEARCH_ROOT}/libGameEngineQ.so*")
foreach(_lib IN LISTS _engine_libs)
    file(COPY "${_lib}" DESTINATION "${DEST}" FOLLOW_SYMLINK_CHAIN)
endforeach()

# 2) 收集构建树内全部第三方 .so 所在目录作为依赖解析搜索目录
file(GLOB_RECURSE _all_sos LIST_DIRECTORIES false "${SEARCH_ROOT}/_deps/*.so*")
set(_search_dirs "${DEST}" "${SEARCH_ROOT}")
foreach(_so IN LISTS _all_sos)
    get_filename_component(_dir "${_so}" DIRECTORY)
    list(APPEND _search_dirs "${_dir}")
endforeach()
list(REMOVE_DUPLICATES _search_dirs)

# 3) 解析可执行文件（及 libGameEngineQ.so）的非系统共享库依赖
set(_inputs "${TARGET_FILE}")
file(GLOB _pkg_engine_so "${DEST}/libGameEngineQ.so")
if(_pkg_engine_so)
    list(APPEND _inputs "${DEST}/libGameEngineQ.so")
endif()

file(GET_RUNTIME_DEPENDENCIES
        EXECUTABLES ${_inputs}
        RESOLVED_DEPENDENCIES_VAR _resolved
        UNRESOLVED_DEPENDENCIES_VAR _unresolved
        DIRECTORIES ${_search_dirs}
        PRE_EXCLUDE_REGEXES "^/lib" "^/usr/lib" "^/System/"
        POST_EXCLUDE_REGEXES "libc\\.so" "libm\\.so" "libpthread" "libdl\\.so" "ld-linux"
)

foreach(_dep IN LISTS _resolved)
    get_filename_component(_dep_dir "${_dep}" DIRECTORY)
    get_filename_component(_dep_name "${_dep}" NAME)
    # 连同同前缀的版本化符号链接一并复制（如 libSDL3.so -> libSDL3.so.0 -> libSDL3.so.0.x.y）
    file(GLOB _chain LIST_DIRECTORIES false "${_dep_dir}/${_dep_name}*")
    foreach(_f IN LISTS _chain)
        file(COPY "${_f}" DESTINATION "${DEST}" FOLLOW_SYMLINK_CHAIN)
    endforeach()
endforeach()
