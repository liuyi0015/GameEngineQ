#include "CityAssetDatabase.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "MeshBuilder.h"
#include "TownExterior.h"

namespace {
    glm::vec3 inverseRotate(const city::BuildingInstance& b, const glm::vec3& p) {
        const float a = 90.0f * static_cast<float>(b.rot) * 3.14159265358979323846f / 180.0f;
        const float c = std::cos(a), s = std::sin(a);
        const float x = p.x - b.cx, z = p.z - b.cz;
        return {x * c + z * s, p.y, -x * s + z * c};
    }
    glm::vec3 inverseRotate(const city::BuildingInstance& b, const city::Vec3f& p) {
        return inverseRotate(b, glm::vec3{p.x, p.y, p.z});
    }
    city::Box3 inverseBox(const city::BuildingInstance& building, const city::Box3& b) {
        const city::Vec3f corners[4] = {{b.minX, b.minY, b.minZ}, {b.maxX, b.minY, b.minZ},
                                        {b.maxX, b.minY, b.maxZ}, {b.minX, b.minY, b.maxZ}};
        glm::vec3 p = inverseRotate(building, corners[0]);
        city::Box3 out{p.x, b.minY, p.z, p.x, b.maxY, p.z};
        for (int i = 1; i < 4; ++i) {
            p = inverseRotate(building, corners[i]);
            out.minX = std::min(out.minX, p.x); out.maxX = std::max(out.maxX, p.x);
            out.minZ = std::min(out.minZ, p.z); out.maxZ = std::max(out.maxZ, p.z);
        }
        return out;
    }
}

CityBuildingAsset makeLocalBuildingAsset(const city::BuildingInstance& worldBuilding) {
    if (!worldBuilding.ramps.empty()) throw std::runtime_error("当前导出器要求楼梯使用台阶盒，不支持 ramps");
    CityBuildingAsset asset;
    asset.local = worldBuilding;
    asset.local.uid = worldBuilding.uid; asset.local.seed = 1; asset.local.cx = 0; asset.local.cz = 0; asset.local.rot = 0;
    auto colored = [&](std::vector<city::ColoredBox>& boxes) { for (auto& cb : boxes) cb.box = inverseBox(worldBuilding, cb.box); };
    auto plain = [&](std::vector<city::Box3>& boxes) { for (auto& b : boxes) b = inverseBox(worldBuilding, b); };
    colored(asset.local.wallBoxes); colored(asset.local.exteriorBoxes); colored(asset.local.interiorBoxes); colored(asset.local.furnitureBoxes);
    plain(asset.local.blockers); plain(asset.local.supportBoxes); plain(asset.local.nonSolidDecorBoxes);
    for (auto& p : asset.local.lampPoints) { const glm::vec3 v = inverseRotate(worldBuilding, p); p = {v.x, v.y, v.z}; }
    for (auto& p : asset.local.exteriorDoorPoints) { const glm::vec3 v = inverseRotate(worldBuilding, p); p = {v.x, v.y, v.z}; }
    const city::Box3 fp{worldBuilding.footprint.minX, 0, worldBuilding.footprint.minZ,
                        worldBuilding.footprint.maxX, 0, worldBuilding.footprint.maxZ};
    const city::Box3 localFp = inverseBox(worldBuilding, fp);
    asset.local.footprint = {localFp.minX, localFp.minZ, localFp.maxX, localFp.maxZ};
    // 先记录原始世界外观，再整体逆变换。这样世界轴凸窗、圆柱分段方向等特殊零件也不会丢失。
    asset.exteriorDetail = buildBuildingExteriorRecipes(worldBuilding, true);
    asset.exteriorCoarse = buildBuildingExteriorRecipes(worldBuilding, false);
    auto localizeExterior = [&](MeshRecipe& recipe) {
        for (auto& p : recipe) {
            switch (p.type) {
                case MeshPrimitiveType::Box:
                    p.center = inverseRotate(worldBuilding, p.center);
                    if (worldBuilding.rot & 1) std::swap(p.size.x, p.size.z);
                    break;
                case MeshPrimitiveType::RotatedBox:
                    p.center = inverseRotate(worldBuilding, p.center);
                    p.yawDeg += 90.0f * static_cast<float>(worldBuilding.rot);
                    break;
                case MeshPrimitiveType::Quad:
                case MeshPrimitiveType::Tri:
                    for (int i = 0; i < (p.type == MeshPrimitiveType::Quad ? 4 : 3); ++i)
                        p.points[static_cast<size_t>(i)] = inverseRotate(worldBuilding, p.points[static_cast<size_t>(i)]);
                    p.normal = inverseRotate(worldBuilding, p.normal + glm::vec3(worldBuilding.cx, 0, worldBuilding.cz));
                    break;
                case MeshPrimitiveType::Cylinder:
                    p.baseCenter = inverseRotate(worldBuilding, p.baseCenter);
                    p.yawDeg += 90.0f * static_cast<float>(worldBuilding.rot);
                    break;
            }
            p.worldUV = true;
        }
    };
    localizeExterior(asset.exteriorDetail.solid); localizeExterior(asset.exteriorDetail.emissive);
    localizeExterior(asset.exteriorCoarse.solid); localizeExterior(asset.exteriorCoarse.emissive);
    asset.local.uid = 0; // 外观已按原 UID 烘焙；实例 UID 只由 scene placement 提供
    MeshBuilder interior;
    interior.recordRecipe = &asset.interior;
    for (const auto& cb : asset.local.interiorBoxes) {
        const auto& b = cb.box;
        interior.addBox({(b.minX + b.maxX) * 0.5f, (b.minY + b.maxY) * 0.5f, (b.minZ + b.maxZ) * 0.5f},
                        {b.maxX - b.minX, b.maxY - b.minY, b.maxZ - b.minZ}, {cb.r, cb.g, cb.b, cb.a}, 2.6f, 2.6f, 63);
    }
    auto preserveWorldUV = [](MeshRecipe& recipe) { for (auto& p : recipe) p.worldUV = true; };
    for (MeshRecipe* recipe : {&asset.exteriorDetail.solid, &asset.exteriorDetail.emissive,
                               &asset.exteriorCoarse.solid, &asset.exteriorCoarse.emissive, &asset.interior}) {
        preserveWorldUV(*recipe);
    }
    return asset;
}
