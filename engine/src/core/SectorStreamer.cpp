#include "SectorStreamer.h"

#include <algorithm>
#include <cmath>

namespace gameengine {

size_t SectorStreamer::addSector(float minX, float minZ, float maxX, float maxZ, void* user) {
    Sector s;
    s.minX = minX; s.maxX = maxX; s.minZ = minZ; s.maxZ = maxZ;
    s.user = user;
    sectors_.push_back(s);
    return sectors_.size() - 1;
}

float SectorStreamer::distanceToSector(const Sector& s, float x, float z) {
    const float dx = std::max({s.minX - x, 0.0f, x - s.maxX});
    const float dz = std::max({s.minZ - z, 0.0f, z - s.maxZ});
    return std::sqrt(dx * dx + dz * dz);
}

void SectorStreamer::update(float camX, float camZ, float actorX, float actorZ,
                            std::vector<SectorLodEvent>& lodOut, std::vector<SectorActiveEvent>& activeOut) {
    lodOut.clear();
    activeOut.clear();
    int meshBudget = cfg_.meshBudget <= 0 ? -1 : cfg_.meshBudget;
    std::vector<size_t> cameraOrder;
    cameraOrder.reserve(sectors_.size());
    for (size_t i = 0; i < sectors_.size(); ++i) cameraOrder.push_back(i);
    std::stable_sort(cameraOrder.begin(), cameraOrder.end(), [&](size_t a, size_t b) {
        return distanceToSector(sectors_[a], camX, camZ) < distanceToSector(sectors_[b], camX, camZ);
    });
    // 有预算时优先相机附近的分桶，避免注册顺序让远处街区抢走首帧加载名额。
    for (const size_t i : cameraOrder) {
        Sector& s = sectors_[i];
        const float d = distanceToSector(s, camX, camZ);
        int wantLod = s.meshLod;
        if (s.meshLod < 0) {
            if (d < cfg_.coarseDist) wantLod = (d < cfg_.detailDist) ? 1 : 0;
        } else if (d > cfg_.unloadDist) {
            wantLod = -1;
        } else {
            wantLod = (d < cfg_.detailDist) ? 1 : 0;
        }
        if (wantLod != s.meshLod && meshBudget != 0) {
            if (meshBudget > 0) --meshBudget;
            s.meshLod = wantLod;
            lodOut.push_back(SectorLodEvent{i, wantLod});
        }
    }
    for (size_t i = 0; i < sectors_.size(); ++i) {
        Sector& s = sectors_[i];
        const float ad = distanceToSector(s, actorX, actorZ);
        const bool wantActive = s.active ? (ad < cfg_.deactiveDist) : (ad < cfg_.activeDist);
        if (wantActive != s.active) {
            s.active = wantActive;
            activeOut.push_back(SectorActiveEvent{i, wantActive});
        }
    }
}

} // namespace gameengine
