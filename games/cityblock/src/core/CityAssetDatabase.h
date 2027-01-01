#pragma once

#include <cstdint>
#include <deque>
#include <future>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "TownPlan.h"
#include "MeshAsset.h"

// 单栋楼的本地资产。几何盒以楼中心为原点；roomsLocal / interiorDoorsLocal /
// roomDoorPtsLocal 仍使用 [0,iw]×[0,id] 的户型规范坐标，供薄荷楼系统直接兼容。
struct CityBuildingAsset {
    city::BuildingInstance local;
    MeshRecipeSet exteriorDetail;
    MeshRecipeSet exteriorCoarse;
    MeshRecipe interior;
};

struct CitySectorAsset {
    MeshRecipeSet detail;
    MeshRecipeSet coarse;
};

struct CityBuildingPlacement {
    uint64_t uid = 0;
    uint32_t seed = 1;
    std::string prefab;
    float cx = 0.0f, cz = 0.0f;
    int rot = 0;
    city::AABB footprint{};
    int floors = 0;
};

struct CityDecorationPlacement {
    std::string prefab;
    float x = 0.0f, z = 0.0f;
    int rot = 0;
};

CityBuildingAsset makeLocalBuildingAsset(const city::BuildingInstance& worldBuilding);
city::BuildingInstance instantiateBuildingAsset(const CityBuildingAsset& asset, const CityBuildingPlacement& placement);
gamejson::Value cityBuildingAssetToJson(const CityBuildingAsset& asset);
bool cityBuildingAssetFromJson(const gamejson::Value& json, CityBuildingAsset& out, std::string& error);

// 游戏运行时唯一城市数据来源：启动只读 scene 索引与轻量楼栋外壳，完整楼栋 prefab 随分桶装载/释放。
class CityAssetDatabase {
public:
    bool load(const std::string& rootDirectory, std::string& error);
    void copyTownPlan(city::CuratedTownPlan& out) const;
    void loadSectorBuildings(city::TownSector& sector); // 同步入口：仅启动时常驻薄荷楼和测试使用
    // 非阻塞入口：后台只读文件/解析 JSON；主线程仅在完整分桶就绪后实例化楼栋。
    bool streamSectorBuildings(city::TownSector& sector);
    void shutdownStreaming(); // 退出或重新加载前显式等待工作线程，不让后台任务悬空
    void unloadSectorBuildings(city::TownSector& sector);
    bool sectorBuildingsLoaded(const city::TownSector& sector) const;

    TownStaticMeshes buildSectorMeshes(const city::TownSector& sector, bool detailed) const;
    Mesh buildBuildingInteriorMesh(const city::BuildingInstance& building) const;
    Mesh buildGroundMesh() const;
    Mesh buildPropMesh(const city::PropSpawn& prop) const;
    const std::string& districtName(float x, float z) const;

    size_t buildingCount() const { return placements_.size(); }
    size_t sectorCount() const { return sectorAssets_.size(); }
    size_t decorationCount() const { return decorationCount_; }
    const std::string& rootDirectory() const { return root_; }

private:
    struct BuildingAssetTask {
        std::string prefab;
        std::future<CityBuildingAsset> result;
    };
    static constexpr size_t MAX_BUILDING_LOAD_TASKS = 2;

    CityBuildingAsset& acquireBuildingAsset(const std::string& prefab);
    city::BuildingInstance buildingShell(uint64_t uid) const;
    void requestBuildingAsset(const std::string& prefab);
    void pumpBuildingAssetLoads();

    std::string root_;
    city::CuratedTownPlan plan_;
    std::unordered_map<std::string, CityBuildingAsset> buildings_;
    std::unordered_map<std::string, MeshRecipeSet> buildingCoarse_;
    std::unordered_map<std::string, size_t> buildingAssetRefs_;
    std::deque<std::string> buildingLoadQueue_;
    std::set<std::string> buildingLoadsRequested_;
    std::vector<BuildingAssetTask> buildingLoadTasks_;
    std::set<std::pair<int, int>> loadedBuildingSectors_;
    std::map<std::pair<int, int>, CitySectorAsset> sectorAssets_;
    std::unordered_map<uint64_t, CityBuildingPlacement> placements_;
    std::unordered_map<uint64_t, std::string> buildingPrefabByUid_;
    std::unordered_map<std::string, MeshRecipe> propRecipes_;
    std::unordered_map<std::string, CitySectorAsset> decorationAssets_;
    std::map<std::pair<int, int>, std::vector<CityDecorationPlacement>> sectorDecorations_;
    size_t decorationCount_ = 0;
    MeshRecipeSet ground_;
    std::vector<std::vector<std::string>> districts_;
    int gridBlocks_ = 4;
};
