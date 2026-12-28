#pragma once

#include <cstddef>
#include <vector>

namespace gameengine {

// 分桶流式加载驱动：纯距离状态机（不依赖 SDL/ECS/渲染/物理，可单测）。
// 用法：游戏侧为每个空间分桶注册 XZ 轴对齐矩形，每帧传入相机与玩家位置，
// 本类按带滞回的距离阈值输出「外观 LOD 切换」与「激活切换」事件，
// 具体建网格/拆实体/补数据由游戏侧在回调里完成。
// - 外观 LOD 跟相机：近精（1）远粗（0），超出 coarseDist 不建，超出 unloadDist 卸载。
// - 激活跟玩家：用于物理体/道具/交互实体等只需在玩家附近存在的东西。
struct SectorStreamerConfig {
    float detailDist = 260.0f;   // 小于此距离外观用精细网格
    float coarseDist = 430.0f;   // 大于此距离不建外观网格（一般略大于雾尽距离）
    float unloadDist = 500.0f;   // 外观网格卸载距离（与 coarseDist 形成滞回）
    float activeDist = 150.0f;   // 激活距离（玩家）
    float deactiveDist = 200.0f; // 回收距离（滞回）
    int meshBudget = 3;          // 单次 update 最多外观 LOD 切换次数；<=0 表示不限
};

struct SectorLodEvent {
    size_t index = 0;  // addSector 返回的分桶序号
    int lod = 0;       // -1 卸载，0 粗，1 精（游戏侧据此建/拆/换网格）
};

struct SectorActiveEvent {
    size_t index = 0;
    bool active = false;
};

class SectorStreamer {
public:
    struct Sector {
        float minX = 0.0f, maxX = 0.0f, minZ = 0.0f, maxZ = 0.0f;
        void* user = nullptr;   // 游戏侧自定义数据（例如指向自己的区块记录）
        int meshLod = -1;       // 当前外观状态：-1 未建，0 粗，1 精
        bool active = false;
    };

    void configure(const SectorStreamerConfig& cfg) { cfg_ = cfg; }
    const SectorStreamerConfig& config() const { return cfg_; }

    // 返回分桶序号（事件里的 index）。登记顺序即遍历顺序，近处优先由游戏侧自行排序。
    size_t addSector(float minX, float minZ, float maxX, float maxZ, void* user = nullptr);
    void clear() { sectors_.clear(); }

    size_t size() const { return sectors_.size(); }
    const Sector& sector(size_t i) const { return sectors_[i]; }

    // 推进状态机并输出本帧事件（状态在事件返回时已同步，游戏侧按事件执行即可）。
    // lodOut/activeOut 在函数内清空重填，可跨帧复用同两个 vector 减少分配。
    void update(float camX, float camZ, float actorX, float actorZ,
                std::vector<SectorLodEvent>& lodOut, std::vector<SectorActiveEvent>& activeOut);

    // 点与分桶矩形的 XZ 距离（点在矩形内为 0）
    static float distanceToSector(const Sector& s, float x, float z);

private:
    SectorStreamerConfig cfg_{};
    std::vector<Sector> sectors_;
};

} // namespace gameengine
