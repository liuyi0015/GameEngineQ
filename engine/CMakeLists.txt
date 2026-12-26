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
