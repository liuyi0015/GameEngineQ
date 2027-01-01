#include "CityWorldGen.h"

#include <algorithm>

namespace city {

const char* buildingKindName(BuildingKind kind) {
    switch (kind) {
        case BuildingKind::Shop: return "便利店";
        case BuildingKind::Cafe: return "咖啡馆";
        case BuildingKind::Apartment: return "公寓";
        case BuildingKind::Office: return "写字楼";
        case BuildingKind::Warehouse: return "仓库";
    }
    return "建筑";
}

void BuildingInstance::localToWorld(float lx, float lz, float& wx, float& wz) const {
    const float dx = lx - iw * 0.5f, dz = lz - id * 0.5f;
    switch (rot & 3) {
        case 0: wx = cx + dx; wz = cz + dz; break;
        case 1: wx = cx - dz; wz = cz + dx; break;
        case 2: wx = cx - dx; wz = cz - dz; break;
        default: wx = cx + dz; wz = cz - dx; break;
    }
}

void BuildingInstance::worldToLocal(float wx, float wz, float& lx, float& lz) const {
    const float dx = wx - cx, dz = wz - cz;
    switch (rot & 3) {
        case 0: lx = dx + iw * 0.5f; lz = dz + id * 0.5f; break;
        case 1: lx = dz + iw * 0.5f; lz = -dx + id * 0.5f; break;
        case 2: lx = -dx + iw * 0.5f; lz = -dz + id * 0.5f; break;
        default: lx = -dz + iw * 0.5f; lz = dx + id * 0.5f; break;
    }
}

Box3 BuildingInstance::localBoxToWorld(float lx0, float lz0, float lx1, float lz1, float wy0, float wy1) const {
    float x0, z0, x1, z1, x2, z2, x3, z3;
    localToWorld(lx0, lz0, x0, z0);
    localToWorld(lx1, lz0, x1, z1);
    localToWorld(lx1, lz1, x2, z2);
    localToWorld(lx0, lz1, x3, z3);
    Box3 b;
    b.minX = std::min({x0, x1, x2, x3});
    b.maxX = std::max({x0, x1, x2, x3});
    b.minZ = std::min({z0, z1, z2, z3});
    b.maxZ = std::max({z0, z1, z2, z3});
    b.minY = wy0;
    b.maxY = wy1;
    return b;
}

} // namespace city
