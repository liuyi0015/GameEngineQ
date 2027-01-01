#pragma once

#include "VillagePlan.h"
#include "ecs/comps/RenderComponents.h"

namespace riverworld::village {

    // 灰盒阶段整村一个静态合批网格；后续可交互建筑再按预制体拆成独立 ECS 实体。
    Mesh buildVillageMesh(const VillagePlan& plan, const terrain::TerrainMap& map);

} // namespace riverworld::village
