cmake_minimum_required(VERSION 4.0)
project("GameEngineQ")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_library(${PROJECT_NAME})

option(GAMEENGINE_BUILD_TESTING "Build GameEngineQ tests" ON)
if(GAMEENGINE_BUILD_TESTING)
    enable_testing()
    add_subdirectory(tests)
endif()
file(GLOB_RECURSE GAMEENGINE_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/**.cpp"
)
#list(SORT GAMEENGINE_SOURCES)

# engine/src 是对外 API 根目录；链接 GameEngineQ 的目标会自动继承该搜索路径。
target_sources(${PROJECT_NAME}
        PRIVATE
        ${GAMEENGINE_SOURCES}
)

# target_sources 只登记文件，不会添加头文件搜索路径；链接引擎的目标需要继承这个目录。
target_include_directories(${PROJECT_NAME} PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
)

# 当前 BUILD_SHARED_LIBS=ON，Windows DLL 需要导出符号才能被 Demo 链接。
set_target_properties(${PROJECT_NAME} PROPERTIES
        WINDOWS_EXPORT_ALL_SYMBOLS ON
)

# 第三方依赖统一由 CMake FetchContent 管理（替代已删除的 setup.ps1）。
# add 之前要先设好的参数，即：使用 ttf 自带的字体库，而不是系统字体库，减少环境依赖。
set(SDLTTF_VENDORED ON)
set(SDLIMAGE_VENDORED ON)
set(SDLMIXER_VENDORED ON)
set(SDLIMAGE_AVIF OFF)   # SDL_image解析avif需要libaom 需要 Perl，且一般用不到 AVIF
set(GLM_BUILD_LIBRARY OFF CACHE BOOL "Build GLM as a compiled library" FORCE)

include(FetchContent)
set(GAMEENGINE_THIRDPARTY_DIR "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty")

# 模块本地缓存第三方依赖源码（engine/thirdparty），构建产物仍隔离在各构建目录 _deps/<name>-build。
# 自带依赖接入方式：直接把含 CMakeLists.txt 的源码目录放到 engine/thirdparty/<目录名> 即可（无需 .git），
# 只要已存在就绝不覆盖、不更新、不触碰其 git 状态；只有目录缺失时才浅克隆补齐。
# submodule_mode：NONE=无子模块，RECURSE=递归子模块，FLAT=仅第一层子模块（不往嵌套层递归）。
# SDL_image 用 FLAT 是因为 JXL 默认 OFF 且 libjxl 嵌套了 Google 源站 skcms 与大型测试库 testdata。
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

# 6 个库固定 tag；glm/tinyobjloader 无固定 tag，沿用原 master/release 分支头（当前远端 HEAD 与本地提交一致）。
gameengine_declare_dependency(box3d         box3d         https://github.com/erincatto/box3d.git          v0.1.0        NONE)
gameengine_declare_dependency(box2d         box2d         https://github.com/erincatto/box2d.git          v3.1.1        NONE)
gameengine_declare_dependency(sdl           SDL           https://github.com/libsdl-org/SDL.git          release-3.4.0 NONE)
gameengine_declare_dependency(sdl_ttf       SDL_ttf       https://github.com/libsdl-org/SDL_ttf.git       release-3.2.2 RECURSE)
gameengine_declare_dependency(sdl_image     SDL_image     https://github.com/libsdl-org/SDL_image.git     release-3.2.6 FLAT)
gameengine_declare_dependency(sdl_mixer     SDL_mixer     https://github.com/libsdl-org/SDL_mixer.git     release-3.2.4 RECURSE)
gameengine_declare_dependency(glm           glm           https://github.com/g-truc/glm.git              master        NONE)
gameengine_declare_dependency(tinyobjloader tinyobjloader https://github.com/tinyobjloader/tinyobjloader.git release     NONE)

FetchContent_MakeAvailable(box3d box2d sdl sdl_ttf sdl_image sdl_mixer glm tinyobjloader)

# harfbuzz.cc 是 unity 源文件，Debug 下生成的 obj 超过 COFF 节数上限，需启用 big-obj
if(MINGW AND TARGET harfbuzz)
    target_compile_options(harfbuzz PRIVATE -Wa,-mbig-obj)
endif()
#
if(MSVC)
    set_target_properties(tinyobjloader_c PROPERTIES
            WINDOWS_EXPORT_ALL_SYMBOLS ON
    )
endif()
# 链接所有依赖（动态）
target_link_libraries(${PROJECT_NAME} PUBLIC
        SDL3::SDL3
        SDL3_ttf::SDL3_ttf
        SDL3_image::SDL3_image
        SDL3_mixer::SDL3_mixer
        box2d::box2d
        box3d::box3d
        glm::glm
        tinyobjloader_c
)
if(MINGW)

endif ()
if(MSVC)
    target_compile_options(GameEngineQ PUBLIC /utf-8)
endif()

# 开发期同步：让可执行文件（在构建根目录）能直接找到引擎动态库与 shader。
if(WIN32)
    # Windows：引擎 DLL 或 shader 变化时立即同步到构建根目录。
    # exe 的 POST_BUILD 在 exe 未重链时不会执行，单靠它同步会出现根目录残留旧引擎 DLL 的问题。
    add_custom_command(TARGET GameEngineQ POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:GameEngineQ>"
            "${CMAKE_BINARY_DIR}/$<TARGET_FILE_NAME:GameEngineQ>"
            VERBATIM
    )
else()
    # Linux/macOS：直接把 libGameEngineQ.so 生成到构建根目录（与 exe 同目录，配合 $ORIGIN RPATH），
    # 不做 POST_BUILD 复制，避免 ELF 间接依赖（libSDL3.so 等）丢失引擎自身的 RUNPATH 解析路径。
    set_target_properties(GameEngineQ PROPERTIES
            LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    )
endif()
add_custom_command(TARGET GameEngineQ POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/engine/assets/shader"
        "${CMAKE_BINARY_DIR}/assets/shader"
        VERBATIM
)

# 2D 贴图 GLSL 源码自动编译：Windows 用仓库自带 glslangValidator.exe；Linux 优先用系统 PATH 里的 glslangValidator。
# 找不到编译器时回退使用仓库已有的预编译 .spv，不阻断配置与构建。
if(WIN32 AND EXISTS "${CMAKE_SOURCE_DIR}/shader-compile/glslangValidator.exe")
    set(GAMEENGINE_GLSLANG "${CMAKE_SOURCE_DIR}/shader-compile/glslangValidator.exe")
elseif(NOT WIN32)
    find_program(GAMEENGINE_GLSLANG NAMES glslangValidator)
endif()

if(GAMEENGINE_GLSLANG)
    set(_shader_dir "${CMAKE_CURRENT_SOURCE_DIR}/assets/shader")
    add_custom_command(
            OUTPUT "${_shader_dir}/texture.vert.spv" "${_shader_dir}/texture.frag.spv"
            COMMAND "${GAMEENGINE_GLSLANG}" texture.vert.glsl -V -o texture.vert.spv
            COMMAND "${GAMEENGINE_GLSLANG}" texture.frag.glsl -V -o texture.frag.spv
            COMMAND ${CMAKE_COMMAND} -E copy_directory "${_shader_dir}" "${CMAKE_BINARY_DIR}/assets/shader"
            WORKING_DIRECTORY "${_shader_dir}"
            DEPENDS "${_shader_dir}/texture.vert.glsl" "${_shader_dir}/texture.frag.glsl"
            COMMENT "Compiling 2D GLSL shaders with glslangValidator"
            VERBATIM
    )
    add_custom_target(GameEngineQShaders DEPENDS "${_shader_dir}/texture.vert.spv" "${_shader_dir}/texture.frag.spv")
    add_dependencies(GameEngineQ GameEngineQShaders)
else()
    message(STATUS "未找到 glslangValidator，2D 着色器将使用仓库已有的预编译 .spv（如需改 shader 可安装 glslang-tools）。")
endif()
