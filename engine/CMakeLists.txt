cmake_minimum_required(VERSION 4.0)
project("GameEngineQ")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_library(${PROJECT_NAME})

if(BUILD_TESTING)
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

include("${CMAKE_SOURCE_DIR}/cmake/DeclareThirdParty.cmake")
# 核心只缓存/声明自身基础依赖（SDL 系与 glm）；box2d/box3d/tinyobjloader 分别由各自插件管理。
set(GAMEENGINE_THIRDPARTY_DIR "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty")

# 核心基础依赖固定 tag（glm 沿用原 master 分支头）。
gameengine_declare_dependency(sdl           SDL           https://github.com/libsdl-org/SDL.git          release-3.4.0 NONE)
gameengine_declare_dependency(sdl_ttf       SDL_ttf       https://github.com/libsdl-org/SDL_ttf.git       release-3.2.2 RECURSE)
gameengine_declare_dependency(sdl_image     SDL_image     https://github.com/libsdl-org/SDL_image.git     release-3.2.6 FLAT)
gameengine_declare_dependency(sdl_mixer     SDL_mixer     https://github.com/libsdl-org/SDL_mixer.git     release-3.2.4 RECURSE)
gameengine_declare_dependency(glm           glm           https://github.com/g-truc/glm.git              master        NONE)

FetchContent_MakeAvailable(sdl sdl_ttf sdl_image sdl_mixer glm)

# harfbuzz.cc 是 unity 源文件，Debug 下生成的 obj 超过 COFF 节数上限，需启用 big-obj
if(MINGW AND TARGET harfbuzz)
    target_compile_options(harfbuzz PRIVATE -Wa,-mbig-obj)
endif()
# 核心链接基础依赖；物理与模型导入库由各插件自行链接并传递给需要的游戏。
target_link_libraries(${PROJECT_NAME} PUBLIC
        SDL3::SDL3
        SDL3_ttf::SDL3_ttf
        SDL3_image::SDL3_image
        SDL3_mixer::SDL3_mixer
        glm::glm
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

# 全部 GLSL（*.vert.glsl / *.frag.glsl）自动编译为 SPIR-V：
# - 源码只放 engine/assets/shader/*.glsl；二进制输出到构建目录 shader_spv/，不往源码树写 .spv。
# - 每个产物同步一份到开发运行目录 <build>/assets/shader/；打包时直接从 shader_spv/ 拷贝纯 .spv。
# - Windows 优先用仓库自带 shader-compile/glslangValidator.exe，否则与 Linux 一样在 PATH 查找；
#   找不到编译器直接 FATAL_ERROR（不静默使用过期预编译二进制掩盖漏编）。
set(_shader_src_dir "${CMAKE_CURRENT_SOURCE_DIR}/assets/shader")
set(_shader_spv_dir "${CMAKE_BINARY_DIR}/shader_spv")
set(_shader_run_dir "${CMAKE_BINARY_DIR}/assets/shader")

set(GAMEENGINE_GLSLANG "")
if(WIN32 AND EXISTS "${CMAKE_SOURCE_DIR}/shader-compile/glslangValidator.exe")
    set(GAMEENGINE_GLSLANG "${CMAKE_SOURCE_DIR}/shader-compile/glslangValidator.exe")
else()
    find_program(GAMEENGINE_GLSLANG NAMES glslangValidator)
endif()
if(NOT GAMEENGINE_GLSLANG)
    message(FATAL_ERROR
            "未找到 glslangValidator。Windows 请确认 shader-compile/glslangValidator.exe 存在；"
            "Linux 请安装 glslang-tools（如 sudo apt install glslang-tools）。")
endif()

file(GLOB _shader_sources CONFIGURE_DEPENDS
        "${_shader_src_dir}/*.vert.glsl"
        "${_shader_src_dir}/*.frag.glsl"
)
if(NOT _shader_sources)
    message(FATAL_ERROR "未在 ${_shader_src_dir} 找到任何 .vert.glsl / .frag.glsl 着色器源码")
endif()

# 从 engine/src/Config.h 读取统一灯光上限，传给 GLSL 宏 MAX_SCENE_LIGHTS，保证 C++ uniform 布局与着色器数组严格一致。
# Config.h 加入 DEPENDS：改 Config.h 里的数值会自动重编全部 .spv（CMake 自身也会因本文件变更重新 configure）。
set(_engine_config_header "${CMAKE_CURRENT_SOURCE_DIR}/src/Config.h")
file(STRINGS "${_engine_config_header}" _kmax_line REGEX "kMaxSceneLights[ \t]*=[ \t]*[0-9]+")
string(REGEX REPLACE ".*kMaxSceneLights[ \t]*=[ \t]*([0-9]+).*" "\\1" _max_scene_lights "${_kmax_line}")
if(NOT _max_scene_lights MATCHES "^[0-9]+$")
    message(FATAL_ERROR "无法从 ${_engine_config_header} 解析 kMaxSceneLights 数值")
endif()
message(STATUS "Engine kMaxSceneLights (C++ & GLSL): ${_max_scene_lights}")

set(_shader_spv_outputs "")
foreach(_shader_src IN LISTS _shader_sources)
    get_filename_component(_shader_filename "${_shader_src}" NAME)
    string(REGEX REPLACE "\\.glsl$" ".spv" _shader_spv_name "${_shader_filename}")
    set(_shader_spv_out "${_shader_spv_dir}/${_shader_spv_name}")
    add_custom_command(
            OUTPUT "${_shader_spv_out}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${_shader_spv_dir}" "${_shader_run_dir}"
            COMMAND "${GAMEENGINE_GLSLANG}" -V -DMAX_SCENE_LIGHTS=${_max_scene_lights} "${_shader_src}" -o "${_shader_spv_out}"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${_shader_spv_out}" "${_shader_run_dir}/${_shader_spv_name}"
            DEPENDS "${_shader_src}" "${_engine_config_header}"
            COMMENT "Compiling GLSL shader ${_shader_spv_name} (MAX_SCENE_LIGHTS=${_max_scene_lights})"
            VERBATIM
    )
    list(APPEND _shader_spv_outputs "${_shader_spv_out}")
endforeach()

add_custom_target(GameEngineQShaders DEPENDS ${_shader_spv_outputs})
add_dependencies(GameEngineQ GameEngineQShaders)
