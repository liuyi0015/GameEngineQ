#include <iostream>
#include <stdexcept>
#include <string>

#include "../src/Config.h"
#include "../src/settlement/VillageHistory.h"

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "用法：CitySettlementExport <历史JSON输出目录>\n";
        return 2;
    }
    try {
        auto params = city::terrain::TerrainParams::makeDefault();
        params.seed = citycfg::TERRAIN_VIEW_SEED;
        params.cellSize = citycfg::TERRAIN_VIEW_CELL_SIZE;
        const auto map = city::terrain::generateTerrain(params);
        const auto village = city::village::generateVillagePlan(map);
        const auto town = city::village::generateMarketTownPlan(village, map);
        const auto riverCity = city::village::generateRiverCityPlan(town, map);
        city::village::exportSettlementHistory(argv[1], map, village, town, riverCity);
        std::cout << "历史场景已冻结：" << argv[1] << "\n"
                  << "stage_0 自然山河 / stage_1 " << village.stageName << "（" << village.houses.size()
                  << "户）/ stage_2 " << town.stageName << "（" << town.houses.size() << "户）/ stage_3 "
                  << riverCity.stageName << "（" << riverCity.houses.size() << "户，" << riverCity.roads.size() << "路段）\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "导出失败：" << e.what() << '\n';
        return 1;
    }
}
