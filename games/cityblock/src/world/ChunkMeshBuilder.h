#pragma once

#include "CityWorldGen.h"
#include "ecs/comps/RenderComponents.h"

// 小车主网格构建（城市楼栋外观、环境和室内由 CityAssetDatabase 从 prefab 实例化）。
void buildPlayerCarMeshes(Mesh& bodyOut, Mesh& lightsOut);
