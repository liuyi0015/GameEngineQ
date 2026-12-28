#include "TestFramework.h"

#include "core/SectorStreamer.h"

using gameengine::SectorActiveEvent;
using gameengine::SectorLodEvent;
using gameengine::SectorStreamer;
using gameengine::SectorStreamerConfig;

namespace {
    SectorStreamerConfig testCfg() {
        SectorStreamerConfig c{};
        c.detailDist = 100.0f;
        c.coarseDist = 200.0f;
        c.unloadDist = 260.0f;
        c.activeDist = 60.0f;
        c.deactiveDist = 90.0f;
        c.meshBudget = 0; // 不限
        return c;
    }
}

TEST_CASE("streamer/sector distance to rect is zero inside and euclidean outside") {
    SectorStreamer::Sector s{};
    s.minX = -50.0f; s.maxX = 50.0f; s.minZ = -50.0f; s.maxZ = 50.0f;
    CHECK_NEAR(SectorStreamer::distanceToSector(s, 0.0f, 0.0f), 0.0f, 1e-5);
    CHECK_NEAR(SectorStreamer::distanceToSector(s, 10.0f, -20.0f), 0.0f, 1e-5);
    CHECK_NEAR(SectorStreamer::distanceToSector(s, 80.0f, 0.0f), 30.0f, 1e-5);
    CHECK_NEAR(SectorStreamer::distanceToSector(s, 80.0f, 90.0f), 50.0f, 1e-4);
}

TEST_CASE("streamer/lod transitions approach and retreat with hysteresis") {
    SectorStreamer st;
    st.configure(testCfg());
    st.addSector(-50.0f, -50.0f, 50.0f, 50.0f);
    std::vector<SectorLodEvent> lod;
    std::vector<SectorActiveEvent> act;

    // 远处：无外观、未激活
    st.update(1000.0f, 0.0f, 1000.0f, 0.0f, lod, act);
    CHECK_TRUE(lod.empty());
    CHECK_TRUE(act.empty());

    // 进入粗模距离：建粗模；玩家仍远，不激活
    st.update(150.0f, 0.0f, 1000.0f, 0.0f, lod, act);
    CHECK_EQ(lod.size(), static_cast<size_t>(1));
    CHECK_EQ(lod[0].lod, 0);
    CHECK_TRUE(act.empty());

    // 进入精模距离：换精模；玩家进入激活距离
    st.update(50.0f, 0.0f, 30.0f, 0.0f, lod, act);
    CHECK_EQ(lod.size(), static_cast<size_t>(1));
    CHECK_EQ(lod[0].lod, 1);
    CHECK_EQ(act.size(), static_cast<size_t>(1));
    CHECK_TRUE(act[0].active);

    // 退回粗模距离：换粗模；玩家在 60~90 滞回区间内仍保持激活
    st.update(150.0f, 0.0f, 75.0f, 0.0f, lod, act);
    CHECK_EQ(lod.size(), static_cast<size_t>(1));
    CHECK_EQ(lod[0].lod, 0);
    CHECK_TRUE(act.empty());

    // 200~260 滞回区间内不卸载
    st.update(230.0f, 0.0f, 1000.0f, 0.0f, lod, act);
    CHECK_TRUE(lod.empty());
    CHECK_EQ(act.size(), static_cast<size_t>(1)); // 玩家走远，激活回收
    CHECK_FALSE(act[0].active);

    // 超出卸载距离才卸载
    st.update(400.0f, 0.0f, 1000.0f, 0.0f, lod, act);
    CHECK_EQ(lod.size(), static_cast<size_t>(1));
    CHECK_EQ(lod[0].lod, -1);
    CHECK_TRUE(act.empty());
}

TEST_CASE("streamer/mesh budget limits transitions per update") {
    SectorStreamer st;
    st.configure(testCfg());
    for (int i = 0; i < 3; ++i) st.addSector(i * 20.0f, -50.0f, i * 20.0f + 10.0f, 50.0f);
    SectorStreamerConfig cfg = testCfg();
    cfg.meshBudget = 1;
    st.configure(cfg);
    std::vector<SectorLodEvent> lod;
    std::vector<SectorActiveEvent> act;

    st.update(0.0f, 0.0f, 0.0f, 0.0f, lod, act);
    CHECK_EQ(lod.size(), static_cast<size_t>(1));
    st.update(0.0f, 0.0f, 0.0f, 0.0f, lod, act);
    CHECK_EQ(lod.size(), static_cast<size_t>(1));
    st.update(0.0f, 0.0f, 0.0f, 0.0f, lod, act);
    CHECK_EQ(lod.size(), static_cast<size_t>(1));
    // 三个分桶都已进入精模状态，之后不再有事件
    st.update(0.0f, 0.0f, 0.0f, 0.0f, lod, act);
    CHECK_TRUE(lod.empty());
    for (size_t i = 0; i < 3; ++i) CHECK_EQ(st.sector(i).meshLod, 1);
}
