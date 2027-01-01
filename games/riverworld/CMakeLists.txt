cmake_minimum_required(VERSION 4.0)
project("RiverWorld")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 山河与村落纯数据核心：不依赖 SDL、窗口或 CityBlock。
add_library(RiverWorldCore STATIC
        src/terrain/TerrainMap.cpp
        src/terrain/TerrainSurvey.cpp
        src/terrain/Vegetation.cpp
        src/terrain/WaterSurface.cpp
        src/settlement/VillagePlan.cpp
        src/settlement/VillageHistory.cpp
        "${CMAKE_SOURCE_DIR}/engine/src/core/Json.cpp"
)
target_include_directories(RiverWorldCore PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_SOURCE_DIR}/engine/src"
)
if(MSVC)
    target_compile_options(RiverWorldCore PUBLIC /utf-8)
endif()

# 纯 CPU 俯视测绘图工具。
add_executable(RiverWorldPreview tools/terrain_preview_main.cpp)
target_link_libraries(RiverWorldPreview PRIVATE RiverWorldCore)

# 3D 山河与历史聚落预览器。
add_executable(RiverWorld3D
        tools/terrain_3d_main.cpp
        src/world/MeshBuilder.cpp
        src/settlement/VillageMesh.cpp
)
target_include_directories(RiverWorld3D PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/world")
target_link_libraries(RiverWorld3D PRIVATE GameEngineQ RiverWorldCore)
gameengine_dev_runtime(RiverWorld3D "${CMAKE_CURRENT_SOURCE_DIR}/assets")
gameengine_package(RiverWorld3D "${CMAKE_CURRENT_SOURCE_DIR}/assets")

# 无窗口历史场景导出器。
add_executable(RiverWorldSettlementExport tools/settlement_export_main.cpp)
target_link_libraries(RiverWorldSettlementExport PRIVATE RiverWorldCore)

if(BUILD_TESTING)
    add_executable(RiverWorldCoreTests
            tests/RiverWorldCoreTests.cpp
            "${CMAKE_SOURCE_DIR}/engine/tests/TestFramework.cpp"
            "${CMAKE_SOURCE_DIR}/engine/tests/TestMain.cpp"
    )
    target_include_directories(RiverWorldCoreTests PRIVATE "${CMAKE_SOURCE_DIR}/engine/tests")
    target_link_libraries(RiverWorldCoreTests PRIVATE RiverWorldCore)
    add_test(NAME RiverWorld.core COMMAND RiverWorldCoreTests)
    set_tests_properties(RiverWorld.core PROPERTIES
            WORKING_DIRECTORY "$<TARGET_FILE_DIR:RiverWorldCoreTests>"
    )
endif()
