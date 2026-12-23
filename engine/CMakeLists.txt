cmake_minimum_required(VERSION 4.0)
project("GameEngineQ")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 编译主程序源文件
file(GLOB_RECURSE GAMEENGINE_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/**.cpp"
)
#list(SORT GAMEENGINE_SOURCES)

add_library(${PROJECT_NAME}
        ${GAMEENGINE_SOURCES}
)

# engine/src 是对外 API 根目录；链接 GameEngineQ 的目标会自动继承该搜索路径。
target_include_directories(${PROJECT_NAME} PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
)

# 当前 BUILD_SHARED_LIBS=ON，Windows DLL 需要导出符号才能被 Demo 链接。
set_target_properties(${PROJECT_NAME} PROPERTIES
        WINDOWS_EXPORT_ALL_SYMBOLS ON
)

# 添加其他第三方库（有Cmake配置文件）
# 记得要先执行库里的ps1脚本
# add之前要先设好的参数，即：使用ttf默认的字体库
set(SDLTTF_VENDORED ON)
#静态库
#link_libraries()
#link_directories()
# 添加 sol 头文件
#target_include_directories(${PROJECT_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/third-party/sol-3.3.0/include)

# 添加从网络获取的库
include(FetchContent)

FetchContent_Declare(box3d
        GIT_REPOSITORY https://github.com/erincatto/box3d.git
        GIT_TAG v0.1.0)
FetchContent_MakeAvailable(box3d)
FetchContent_Declare(box2d
        GIT_REPOSITORY https://github.com/erincatto/box2d.git
        GIT_TAG v3.1.1)
FetchContent_MakeAvailable(box2d)
FetchContent_Declare(SDL
        GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
        GIT_TAG release-3.4.0
)
FetchContent_MakeAvailable(SDL)
FetchContent_Declare(SDL_ttf
        GIT_REPOSITORY https://github.com/libsdl-org/SDL_ttf.git
        GIT_TAG release-3.2.2
)
FetchContent_MakeAvailable(SDL_ttf)
FetchContent_Declare(SDL_image
        GIT_REPOSITORY https://github.com/libsdl-org/SDL_image.git
        GIT_TAG release-3.2.6
#有个依赖的依赖拉不下来，先不要递归
#        GIT_SUBMODULES_RECURSE FALSE
)
FetchContent_MakeAvailable(SDL_image)
FetchContent_Declare(SDL_mixer
        GIT_REPOSITORY https://github.com/libsdl-org/SDL_mixer.git
        GIT_TAG release-3.2.4
)
FetchContent_MakeAvailable(SDL_mixer)
FetchContent_Declare(glm
        GIT_REPOSITORY https://github.com/g-truc/glm.git
)

set(GLM_BUILD_LIBRARY OFF CACHE BOOL "Build GLM as a compiled library" FORCE)

FetchContent_MakeAvailable(glm)

FetchContent_Declare(tinyobjloader
        GIT_REPOSITORY https://github.com/tinyobjloader/tinyobjloader.git
        GIT_TAG release
)
FetchContent_MakeAvailable(tinyobjloader)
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
    target_compile_options(GameEngineQ PRIVATE /utf-8)
endif()