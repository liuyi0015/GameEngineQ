#pragma once

#include "TownPlan.h"
#include "ecs/comps/RenderComponents.h"

struct TownStaticMeshes {
    Mesh road;     // 沥青路面（3d_tex_lambert_fog + 沥青贴图）
    Mesh walk;     // 人行道/铺装平台（3d_tex_lambert_fog + 人行道贴图）
    Mesh solid;    // 楼体结构墙、屋顶、阳台、园林装饰、山体（3d_tex_lambert_fog + 灰泥贴图乘顶点色）
    Mesh emissive; // 亮灯窗户、路灯灯头、灯笼串灯（3d_tex_unlit 顶点色直出）
};

// 一次性生成整座手工固定城「夕坂」的静态外观网格（楼体外观已含全部楼栋，无重复区块拼接）
TownStaticMeshes buildTownStaticMeshes(const city::CuratedTownPlan& plan);

// 流式游戏只常驻大地围裙；道路/人行道随空间分桶和楼体外观一起建拆，detailed=false 为远距粗 LOD。
TownStaticMeshes buildTownGroundMeshes();
// 全城道路接口保留给小规模场景与测试。
TownStaticMeshes buildTownRoadMeshes(const city::CuratedTownPlan& plan);
TownStaticMeshes buildSectorMeshes(const city::CuratedTownPlan& plan, const city::TownSector& sec, bool detailed);
