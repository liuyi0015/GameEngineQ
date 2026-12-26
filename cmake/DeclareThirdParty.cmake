# 模块级第三方依赖声明助手：由各模块（核心 engine 或具体插件）各自 include 后声明自己的依赖。
# 本地缓存默认放在 engine/thirdparty/<目录名>（与现有缓存位置一致，可直接复用已有源码而不重新克隆），
# 调用方也可在 include 前自定义 GAMEENGINE_THIRDPARTY_DIR 指定模块自己的缓存目录。
include(FetchContent)

if(NOT DEFINED GAMEENGINE_THIRDPARTY_DIR)
    set(GAMEENGINE_THIRDPARTY_DIR "${CMAKE_SOURCE_DIR}/engine/thirdparty")
endif()

function(gameengine_declare_dependency name local_dir repo git_tag submodule_mode)
    set(_dest "${GAMEENGINE_THIRDPARTY_DIR}/${local_dir}")

    if(NOT EXISTS "${_dest}/CMakeLists.txt")
        if(EXISTS "${_dest}")
            message(FATAL_ERROR
                    "第三方目录 ${_dest} 已存在但缺少 CMakeLists.txt。\n"
                    "为避免误删文件不会自动清理：请手动移走或删除该目录后重新配置，或放入完整源码。")
        endif()

        find_package(Git QUIET)
        if(NOT Git_FOUND)
            message(FATAL_ERROR
                    "本地缺少依赖 ${_dest} 且未找到 Git 无法自动拉取。\n"
                    "请安装 Git 后重试，或手动将含 CMakeLists.txt 的依赖源码放入 ${_dest}。")
        endif()

        # 先克隆到 thirdparty 下同级的随机临时目录，全部成功后再整体改名，避免半成品污染缓存目录。
        string(RANDOM LENGTH 8 ALPHABET abcdefghijklmnopqrstuvwxyz0123456789 _rand)
        set(_stage "${GAMEENGINE_THIRDPARTY_DIR}/.cache_tmp_${name}_${_rand}")
        file(MAKE_DIRECTORY "${GAMEENGINE_THIRDPARTY_DIR}")
        message(STATUS "本地未找到 ${local_dir}，自动浅克隆到模块缓存: ${repo} (${git_tag})")

        execute_process(
                COMMAND "${GIT_EXECUTABLE}" clone --depth 1 --branch "${git_tag}" --single-branch -- "${repo}" "${_stage}"
                RESULT_VARIABLE _rc ERROR_VARIABLE _err)
        if(_rc EQUAL 0 AND NOT submodule_mode STREQUAL "NONE")
            set(_sub_common --init --jobs 4)
            if(submodule_mode STREQUAL "RECURSE")
                list(APPEND _sub_common --recursive)
            endif()
            # 与旧 setup.ps1 一致：子模块先试 --depth 1，失败退回非浅层再试一次
            execute_process(
                    COMMAND "${GIT_EXECUTABLE}" -C "${_stage}" submodule update --depth 1 ${_sub_common}
                    RESULT_VARIABLE _rc ERROR_VARIABLE _err)
            if(NOT _rc EQUAL 0)
                message(STATUS "${name} 子模块浅克隆失败，退回完整深度重试")
                execute_process(
                        COMMAND "${GIT_EXECUTABLE}" -C "${_stage}" submodule update ${_sub_common}
                        RESULT_VARIABLE _rc ERROR_VARIABLE _err)
            endif()
        endif()

        if(NOT _rc EQUAL 0)
            file(REMOVE_RECURSE "${_stage}")
            message(FATAL_ERROR "拉取第三方依赖 ${local_dir} 失败（已清理临时目录）：\n${_err}")
        endif()

        # 若并发配置刚好已生成目标目录，丢弃本次临时目录；否则整体原子改名（同目录卷内移动，.git 相对链接不受影响）。
        if(EXISTS "${_dest}")
            file(REMOVE_RECURSE "${_stage}")
        else()
            file(RENAME "${_stage}" "${_dest}")
        endif()
    endif()

    # 仅以本地 SOURCE_DIR 交给 FetchContent 挂载（不带下载方式，FetchContent 不会下载或删除本地源码）。
    FetchContent_Declare(${name}
            SOURCE_DIR "${_dest}"
            BINARY_DIR "${CMAKE_BINARY_DIR}/_deps/${name}-build"
    )
endfunction()
