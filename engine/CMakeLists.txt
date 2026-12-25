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

# 添加其他第三方库（有Cmake配置文件）
# 第三方源码由根目录 setup.ps1 准备
# add之前要先设好的参数，即：使用ttf默认的字体库，而不是系统字体库，可以减少环境依赖，避免在不同电脑上运行时找不到字体库。
set(SDLTTF_VENDORED ON)
set(SDLIMAGE_VENDORED ON)
set(SDLMIXER_VENDORED ON)
set(SDLIMAGE_AVIF OFF)   # SDL_image解析avif需要libaom 需要 Perl，且一般用不到 AVIF
#静态库
#link_libraries()
#link_directories()
# 添加 sol 头文件
#target_include_directories(${PROJECT_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/third-party/sol-3.3.0/include)

set(GAMEENGINE_THIRDPARTY_DIR "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty")

foreach (dependency IN ITEMS box3d box2d SDL SDL_ttf SDL_image SDL_mixer glm tinyobjloader)
    if (NOT EXISTS "${GAMEENGINE_THIRDPARTY_DIR}/${dependency}/CMakeLists.txt")
        message(FATAL_ERROR "Missing dependency ${dependency}. Run ${CMAKE_SOURCE_DIR}/setup.ps1 first.")
    endif ()
endforeach ()

add_subdirectory("${GAMEENGINE_THIRDPARTY_DIR}/box3d" "${CMAKE_BINARY_DIR}/_deps/box3d-build")
add_subdirectory("${GAMEENGINE_THIRDPARTY_DIR}/box2d" "${CMAKE_BINARY_DIR}/_deps/box2d-build")
add_subdirectory("${GAMEENGINE_THIRDPARTY_DIR}/SDL" "${CMAKE_BINARY_DIR}/_deps/sdl-build")
add_subdirectory("${GAMEENGINE_THIRDPARTY_DIR}/SDL_ttf" "${CMAKE_BINARY_DIR}/_deps/sdl_ttf-build")
add_subdirectory("${GAMEENGINE_THIRDPARTY_DIR}/SDL_image" "${CMAKE_BINARY_DIR}/_deps/sdl_image-build")
add_subdirectory("${GAMEENGINE_THIRDPARTY_DIR}/SDL_mixer" "${CMAKE_BINARY_DIR}/_deps/sdl_mixer-build")

# harfbuzz.cc 是 unity 源文件，Debug 下生成的 obj 超过 COFF 节数上限，需启用 big-obj
if(MINGW AND TARGET harfbuzz)
    target_compile_options(harfbuzz PRIVATE -Wa,-mbig-obj)
endif()

set(GLM_BUILD_LIBRARY OFF CACHE BOOL "Build GLM as a compiled library" FORCE)
add_subdirectory("${GAMEENGINE_THIRDPARTY_DIR}/glm" "${CMAKE_BINARY_DIR}/_deps/glm-build")
add_subdirectory("${GAMEENGINE_THIRDPARTY_DIR}/tinyobjloader" "${CMAKE_BINARY_DIR}/_deps/tinyobjloader-build")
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