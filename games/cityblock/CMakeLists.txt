cmake_minimum_required(VERSION 4.0)
project("CityBlockGame")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(${PROJECT_NAME}
        src/main.cpp
        src/CityApplication.cpp
        src/core/CityRules.cpp
        src/core/WalkPhysics.cpp
        src/core/BuildingInstance.cpp
        src/core/CityAssetDatabase.cpp
        src/core/InteriorAudit.cpp
        src/core/Prefab.cpp
        src/world/PrefabRuntime.cpp
        src/world/MeshBuilder.cpp
        src/world/MeshAsset.cpp
        src/world/ChunkMeshBuilder.cpp
)
target_include_directories(${PROJECT_NAME} PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/core"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/world"
)
if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /utf-8)
endif()

if(WIN32)
    enable_language(RC)
    target_sources(${PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/app_icon.rc")
endif()

if(NOT TARGET Physics3DPlugin)
    message(FATAL_ERROR "CityBlockGame 需要 Physics3DPlugin，请在根 CMakeLists.txt 保留 add_subdirectory(plugins/Physics3DPlugin)")
endif()
if(NOT TARGET ModelPlugin)
    message(FATAL_ERROR "CityBlockGame 需要 ModelPlugin 加载角色模型，请在根 CMakeLists.txt 保留 add_subdirectory(plugins/ModelPlugin)")
endif()
if(NOT TARGET DevToolPlugin)
    message(FATAL_ERROR "CityBlockGame 需要 DevToolPlugin 提供 F5 热重载与 F8 反馈打点，请在根 CMakeLists.txt 保留 add_subdirectory(plugins/DevToolPlugin)")
endif()
if(NOT TARGET Particle3DPlugin)
    message(FATAL_ERROR "CityBlockGame 需要 Particle3DPlugin 提供交互粒子，请在根 CMakeLists.txt 保留 add_subdirectory(plugins/Particle3DPlugin)")
endif()
target_link_libraries(${PROJECT_NAME} PRIVATE GameEngineQ Physics3DPlugin ModelPlugin DevToolPlugin Particle3DPlugin)

gameengine_dev_runtime(${PROJECT_NAME} "${CMAKE_CURRENT_SOURCE_DIR}/assets")
gameengine_package(${PROJECT_NAME} "${CMAKE_CURRENT_SOURCE_DIR}/assets")

# 仅修改 JSON 时游戏不会重新链接，POST_BUILD 不会执行；显式让每次构建游戏都先同步运行资产。
add_custom_target(CityBlockAssets
        COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/assets"
        "$<TARGET_FILE_DIR:${PROJECT_NAME}>/assets"
        COMMENT "同步 CityBlock 运行资产"
        VERBATIM
)
add_dependencies(${PROJECT_NAME} CityBlockAssets)

# 旧生成器只在这个独立工具中运行；游戏目标不链接城市生成器。
add_executable(CityBlockAssetExport
        tools/city_asset_export_main.cpp
        src/core/CityRules.cpp
        src/core/WalkPhysics.cpp
        src/core/CityWorldGen.cpp
        src/core/BuildingInstance.cpp
        src/core/InteriorAudit.cpp
        src/core/TownPlan.cpp
        src/core/CityAssetBake.cpp
        src/core/CityAssetDatabase.cpp
        src/world/MeshBuilder.cpp
        src/world/MeshAsset.cpp
        src/world/TownExterior.cpp
)
target_include_directories(CityBlockAssetExport PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/core"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/world"
)
target_compile_definitions(CityBlockAssetExport PRIVATE CITYBLOCK_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(CityBlockAssetExport PRIVATE GameEngineQ)
set_target_properties(CityBlockAssetExport PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
if(MSVC)
    target_compile_options(CityBlockAssetExport PRIVATE /utf-8)
endif()

if(BUILD_TESTING)
    add_executable(CityBlockCoreTests
            tests/CityBlockCoreTests.cpp
            src/core/CityRules.cpp
            src/core/WalkPhysics.cpp
            src/core/CityWorldGen.cpp
            src/core/BuildingInstance.cpp
            src/core/InteriorAudit.cpp
            src/core/TownPlan.cpp
            src/core/Prefab.cpp
            "${CMAKE_SOURCE_DIR}/engine/src/core/Json.cpp"
            "${CMAKE_SOURCE_DIR}/engine/tests/TestFramework.cpp"
            "${CMAKE_SOURCE_DIR}/engine/tests/TestMain.cpp"
    )
    target_include_directories(CityBlockCoreTests PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/src"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/core"
            "${CMAKE_SOURCE_DIR}/engine/src"
            "${CMAKE_SOURCE_DIR}/engine/tests"
    )
    target_compile_definitions(CityBlockCoreTests PRIVATE
            CITYBLOCK_ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets")
    if(MSVC)
        target_compile_options(CityBlockCoreTests PRIVATE /utf-8)
    endif()
    add_test(NAME CityBlock.core COMMAND CityBlockCoreTests)
    set_tests_properties(CityBlock.core PROPERTIES
            WORKING_DIRECTORY "$<TARGET_FILE_DIR:CityBlockCoreTests>"
    )
endif()
