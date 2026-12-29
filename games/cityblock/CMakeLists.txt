cmake_minimum_required(VERSION 4.0)
project("CityBlockGame")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(${PROJECT_NAME}
        src/main.cpp
        src/CityApplication.cpp
        src/core/CityRules.cpp
        src/core/WalkPhysics.cpp
        src/core/CityWorldGen.cpp
        src/core/InteriorAudit.cpp
        src/core/TownPlan.cpp
        src/core/Prefab.cpp
        src/world/PrefabRuntime.cpp
        src/world/MeshBuilder.cpp
        src/world/ChunkMeshBuilder.cpp
        src/world/TownExterior.cpp
        src/terrain/TerrainMap.cpp
        src/terrain/TerrainSurvey.cpp
        src/terrain/Vegetation.cpp
        src/settlement/VillagePlan.cpp
        src/settlement/VillageHistory.cpp
        src/settlement/VillageMesh.cpp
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

# 显式依赖：引擎本体与 3D 物理插件（路边纸箱/垃圾桶动态刚体）。需要哪些插件就在根 CMakeLists 保留对应 add_subdirectory。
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

# 开发期 exe 输出到构建根目录并同步 DLL/着色器/字体；打包目标由引擎根 CMake 提供。
gameengine_dev_runtime(${PROJECT_NAME} "${CMAKE_CURRENT_SOURCE_DIR}/assets")
gameengine_package(${PROJECT_NAME} "${CMAKE_CURRENT_SOURCE_DIR}/assets")

# 纯逻辑核心单测（不链接引擎与 SDL，秒级编译运行）。
if(BUILD_TESTING)
    add_executable(CityBlockCoreTests
            tests/CityBlockCoreTests.cpp
            src/core/CityRules.cpp
            src/core/WalkPhysics.cpp
            src/core/CityWorldGen.cpp
            src/core/InteriorAudit.cpp
            src/core/TownPlan.cpp
            src/core/Prefab.cpp
            src/terrain/TerrainMap.cpp
            src/terrain/TerrainSurvey.cpp
            src/terrain/Vegetation.cpp
            src/settlement/VillagePlan.cpp
        src/settlement/VillageHistory.cpp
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

# 纯 CPU 自然底图预览工具：不链 SDL/引擎，直接输出高度场、用地分区与推荐选址 PNG。
add_executable(CityTerrainPreview
        tools/terrain_preview_main.cpp
        src/terrain/TerrainMap.cpp
        src/terrain/TerrainSurvey.cpp
)
if(MSVC)
    target_compile_options(CityTerrainPreview PRIVATE /utf-8)
endif()

# 3D 山河底图预览器（独立窗口，不影响 CityBlockGame；链接引擎 3D 管线与地形纯数据模块）
add_executable(CityTerrain3D
        tools/terrain_3d_main.cpp
        src/terrain/TerrainMap.cpp
        src/terrain/Vegetation.cpp
        src/settlement/VillagePlan.cpp
        src/settlement/VillageHistory.cpp
        src/settlement/VillageMesh.cpp
        src/world/MeshBuilder.cpp
)
target_include_directories(CityTerrain3D PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/world"
)
target_link_libraries(CityTerrain3D PRIVATE GameEngineQ)
if(MSVC)
    target_compile_options(CityTerrain3D PRIVATE /utf-8)
endif()
gameengine_dev_runtime(CityTerrain3D "${CMAKE_CURRENT_SOURCE_DIR}/assets")

# 无窗口历史场景导出器：冻结自然参数与村落/集镇完整规划，供预览器与历史展览读取。
add_executable(CitySettlementExport
        tools/settlement_export_main.cpp
        src/terrain/TerrainMap.cpp
        src/terrain/Vegetation.cpp
        src/settlement/VillagePlan.cpp
        src/settlement/VillageHistory.cpp
        "${CMAKE_SOURCE_DIR}/engine/src/core/Json.cpp"
)
target_include_directories(CitySettlementExport PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_SOURCE_DIR}/engine/src"
)
if(MSVC)
    target_compile_options(CitySettlementExport PRIVATE /utf-8)
endif()
