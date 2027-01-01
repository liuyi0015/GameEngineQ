#pragma once

#include <string>

#include "VillagePlan.h"
#include "core/Json.h"

namespace riverworld::village {

    gamejson::Value villagePlanToJson(const VillagePlan& plan);
    VillagePlan villagePlanFromJson(const gamejson::Value& value);

    // 冻结四个时代：自然只保存可复现地形参数，后续阶段保存完整规划与历史事件。
    void exportSettlementHistory(const std::string& outputDir, const terrain::TerrainMap& map,
                                 const VillagePlan& village, const VillagePlan& town, const VillagePlan& city);
    VillagePlan loadVillagePlanJson(const std::string& path);

} // namespace riverworld::village
