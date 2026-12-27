#pragma once

#include "CityWorldGen.h"
#include "ecs/comps/RenderComponents.h"

// 室内合并网格与小车主网格构建（楼栋外观与城区园林街景由 TownExterior 负责）
Mesh buildBuildingInteriorMesh(const city::BuildingInstance& b);
void buildPlayerCarMeshes(Mesh& bodyOut, Mesh& lightsOut);
