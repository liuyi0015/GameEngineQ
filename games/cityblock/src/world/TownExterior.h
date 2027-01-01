#pragma once

#include "TownPlan.h"
#include "ecs/comps/RenderComponents.h"
#include "MeshAsset.h"

// 一次性生成整座手工固定城「夕坂」的静态外观网格（楼体外观已含全部楼栋，无重复区块拼接）
TownStaticMeshes buildTownStaticMeshes(const city::CuratedTownPlan& plan);

// 流式游戏只常驻大地围裙；道路/人行道随空间分桶和楼体外观一起建拆，detailed=false 为远距粗 LOD。
TownStaticMeshes buildTownGroundMeshes();
// 全城道路接口保留给小规模场景与测试。
TownStaticMeshes buildTownRoadMeshes(const city::CuratedTownPlan& plan);
TownStaticMeshes buildSectorMeshes(const city::CuratedTownPlan& plan, const city::TownSector& sec, bool detailed);

// 仅供 CityBlockAssetExport 离线烘焙：单楼外观与不含楼体的分桶环境。
MeshRecipeSet buildBuildingExteriorRecipes(const city::BuildingInstance& building, bool detailed);
MeshRecipeSet buildSectorEnvironmentRecipes(const city::CuratedTownPlan& plan, const city::TownSector& sec, bool detailed);
MeshRecipeSet buildGroundRecipes();
