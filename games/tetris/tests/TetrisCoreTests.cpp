#include "TestFramework.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "core/BattleJudge.h"
#include "core/KeyBindings.h"
#include "core/SimClock.h"
#include "core/TetrisCore.h"

using tetris::BattleJudge;
using tetris::BoardConfig;
using tetris::CellPos;
using tetris::COLS;
using tetris::KeyInputState;
using tetris::ROWS;
using tetris::SimClock;
using tetris::SkillMode;
using tetris::TetrisCore;

namespace {
    // 测试用逻辑键码（任意互不相同的整数下标，与 Python data 默认键位一一对应，不需要 SDL）。
    constexpr int K_SPACE = 40, K_LEFT = 41, K_RIGHT = 42, K_UP = 43, K_DOWN = 44;
    constexpr int K_A = 45, K_D = 46, K_W = 47, K_S = 48, K_ENTER = 49;

    BoardConfig makeConfig(int playerCount = 1, SkillMode mode = SkillMode::Disabled,
                           uint32_t seed = 1, bool allowFallback = false) {
        BoardConfig cfg;
        cfg.playerCount = playerCount;
        cfg.mode = mode;
        cfg.seed = seed;
        cfg.allowInputFallback = allowFallback;
        // 与 util.py getkeys(1)/getkeys(2) 默认顺序一致：[技能, 左, 右, 旋转, 软降]
        cfg.keys0 = {K_SPACE, K_LEFT, K_RIGHT, K_UP, K_DOWN};
        cfg.keys1 = {K_SPACE, K_A, K_D, K_W, K_S};
        if (playerCount == 2) {
            cfg.keys0 = {K_SPACE, K_A, K_D, K_W, K_S};         // P1: Skill_Key1=space, a, d, w, s
            cfg.keys1 = {K_ENTER, K_LEFT, K_RIGHT, K_UP, K_DOWN}; // P2: Skill_Key2=enter, left...
        }
        cfg.fallbackArrowKeys = {K_LEFT, K_RIGHT, K_UP, K_DOWN};
        cfg.fallbackWasdKeys = {K_A, K_D, K_W, K_S};
        return cfg;
    }

    KeyInputState makeInput(std::initializer_list<int> held = {}, std::initializer_list<int> pressed = {}) {
        KeyInputState in;
        for (int k : held) {
            if (k >= 0 && k < tetris::KEY_CAPACITY) in.held.set(k);
        }
        for (int k : pressed) {
            if (k >= 0 && k < tetris::KEY_CAPACITY) in.pressed.set(k);
        }
        return in;
    }

    std::vector<int> cellsToPairs(const std::vector<CellPos>& cells) {
        std::vector<int> out;
        for (const auto& c : cells) out.push_back(c.row * 100 + c.col);
        std::sort(out.begin(), out.end());
        return out;
    }

    std::vector<int> markPairs(const TetrisCore& core) {
        std::vector<int> out;
        for (int r = 0; r < ROWS; ++r)
            for (int c = 0; c < COLS; ++c)
                if (core.isBlinking(r, c)) out.push_back(r * 100 + c);
        std::sort(out.begin(), out.end());
        return out;
    }

    std::vector<CellPos> pairsToCells(std::initializer_list<std::pair<int, int>> list) {
        std::vector<CellPos> out;
        for (auto [r, c] : list) out.push_back(CellPos{r, c});
        return out;
    }

    bool noOverlapWithFixed(const TetrisCore& core, const std::array<CellPos, 4>& cells) {
        for (const auto& p : cells) {
            if (core.at(p.row, p.col) != tetris::EMPTY_CELL) return false;
        }
        return true;
    }

    std::filesystem::path tempDataPath(const std::string& tag) {
        return std::filesystem::temp_directory_path() / ("ge_q_tetris_data_" + tag + ".tmp");
    }
}

TEST_CASE("tetris_fixed/clock pause and stop freeze simulated time") {
    SimClock clock;
    clock.startrecord();
    clock.update(1200);
    CHECK_EQ(clock.getrecordstime(), 1);
    clock.pauserecord();
    clock.pauserecord(); // 重复暂停幂等
    clock.update(99999);
    CHECK_EQ(clock.getrecordms(), 1200);
    clock.continuerecord();
    clock.update(900);
    CHECK_EQ(clock.getrecordstime(), 2);
    clock.stoprecord();
    clock.update(5000);
    CHECK_EQ(clock.getrecordms(), 2100);
}

TEST_CASE("tetris_fixed/fixed full rows and adjacent deletions compact once without skipping") {
    tetris::FixedBoard group;
    const int fullA = ROWS - 1, fullB = ROWS - 2;
    std::vector<CellPos> toMark;
    for (int r : {fullA, fullB}) {
        for (int c = 0; c < COLS; ++c) {
            group.setCell(r, c, 1);
            toMark.push_back(CellPos{r, c});
        }
    }
    group.setCell(3, 2, 4);
    group.setCell(9, 2, 4);
    group.setCell(1, 7, 4);

    CHECK_EQ(group.markPositions(toMark), 40);
    CHECK_TRUE(group.hasClearing());
    CHECK_EQ(group.updateMs(tetris::CLEAR_ANIMATION_MS), 40);
    CHECK_FALSE(group.hasClearing());
    CHECK_EQ(group.occupiedCount(), 3);

    // 第 2 列的两个幸存者在压实后应占据底部两行且保持上下相对顺序
    CHECK_EQ(group.at(ROWS - 2, 2), 4);
    CHECK_EQ(group.at(ROWS - 1, 2), 4);
    CHECK_EQ(group.at(ROWS - 1, 7), 4); // 第 7 列唯一幸存者压实落底到最后一行
}

TEST_CASE("tetris_fixed/fixed irregular holes and mid-batch extra marks delete all and compact per column") {
    tetris::FixedBoard group;
    for (int r = 0; r < ROWS; ++r)
        for (int c = 0; c < COLS; ++c)
            group.setCell(r, c, (r * 3 + c) % 5);

    std::vector<CellPos> holes;
    std::set<int> markedSet;
    for (int r = 0; r < ROWS; ++r) {
        for (int c = 0; c < COLS; ++c) {
            if ((r * 7 + c * 3) % 11 < 3) {
                holes.push_back(CellPos{r, c});
                markedSet.insert(r * 100 + c);
            }
        }
    }
    // 记录第 3 列初始颜色从上到下序列
    std::vector<int> initialCol3;
    for (int r = 0; r < ROWS; ++r) initialCol3.push_back(group.at(r, 3));

    group.markPositions(holes);
    group.updateMs(300);
    // 闪到一半再补一批洞，不会重置批次计时也不会漏删
    for (const auto& p : pairsToCells({{0, 0}, {1, 0}, {8, 15}})) {
        group.markPositions({p});
        markedSet.insert(p.row * 100 + p.col);
    }
    const int removed = group.updateMs(tetris::CLEAR_ANIMATION_MS - 300);
    CHECK_EQ(removed, static_cast<int>(markedSet.size()));
    CHECK_EQ(group.occupiedCount(), ROWS * COLS - static_cast<int>(markedSet.size()));

    // 每一列底部连续无空洞且第 3 列颜色相对顺序不变
    for (int c = 0; c < COLS; ++c) {
        int countCol = 0;
        for (int r = 0; r < ROWS; ++r) if (group.at(r, c) != tetris::EMPTY_CELL) ++countCol;
        for (int r = ROWS - countCol; r < ROWS; ++r) CHECK_TRUE(group.at(r, c) != tetris::EMPTY_CELL);
        for (int r = 0; r < ROWS - countCol; ++r) CHECK_EQ(group.at(r, c), tetris::EMPTY_CELL);
    }
    std::vector<int> remainingCol3;
    for (int r = 0; r < ROWS; ++r) {
        if (!markedSet.count(r * 100 + 3)) remainingCol3.push_back(initialCol3[r]);
    }
    std::vector<int> actualCol3;
    for (int r = 0; r < ROWS; ++r)
        if (group.at(r, 3) != tetris::EMPTY_CELL) actualCol3.push_back(group.at(r, 3));
    CHECK_EQ(actualCol3, remainingCol3);
}

TEST_CASE("tetris_fixed/piece left repeat 80ms and direction switch responds immediately") {
    std::array<std::bitset<tetris::KEY_CAPACITY>, 5> keys{};
    keys[1].set(K_LEFT); keys[2].set(K_RIGHT); keys[3].set(K_UP); keys[4].set(K_DOWN);
    auto canOccupy = [](const std::array<CellPos, 4>& cells) {
        for (const auto& p : cells) {
            if (p.row < 0 || p.row >= ROWS || p.col < 0 || p.col >= COLS) return false;
        }
        return true;
    };
    tetris::ActivePiece p;
    p.shape = 1;
    p.anchorRow = 0;
    p.anchorCol = 10;

    p.updateMs(0, canOccupy, keys, makeInput({K_LEFT}).held, makeInput({K_LEFT}).pressed);
    CHECK_EQ(p.anchorCol, 9);
    p.updateMs(79, canOccupy, keys, makeInput({K_LEFT}).held, makeInput({}).pressed);
    CHECK_EQ(p.anchorCol, 9);
    p.updateMs(1, canOccupy, keys, makeInput({K_LEFT}).held, makeInput({}).pressed);
    CHECK_EQ(p.anchorCol, 8);
    p.updateMs(0, canOccupy, keys, makeInput({K_RIGHT}).held, makeInput({K_RIGHT}).pressed);
    CHECK_EQ(p.anchorCol, 9);
}

TEST_CASE("tetris_fixed/piece soft drop 30ms and normal gravity 800ms") {
    std::array<std::bitset<tetris::KEY_CAPACITY>, 5> keys{};
    keys[4].set(K_DOWN);
    auto canOccupy = [](const std::array<CellPos, 4>& cells) {
        for (const auto& p : cells) {
            if (p.row < 0 || p.row >= ROWS || p.col < 0 || p.col >= COLS) return false;
        }
        return true;
    };
    tetris::ActivePiece soft;
    soft.shape = 1; soft.anchorCol = 5;
    soft.updateMs(29, canOccupy, keys, makeInput({K_DOWN}).held, {});
    CHECK_EQ(soft.anchorRow, 0);
    soft.updateMs(1, canOccupy, keys, makeInput({K_DOWN}).held, {});
    CHECK_EQ(soft.anchorRow, 1);

    tetris::ActivePiece normal;
    normal.shape = 1; normal.anchorCol = 5;
    normal.updateMs(799, canOccupy, keys, {}, {});
    CHECK_EQ(normal.anchorRow, 0);
    normal.updateMs(1, canOccupy, keys, {}, {});
    CHECK_EQ(normal.anchorRow, 1);
}

TEST_CASE("tetris_fixed/piece rotation wall blocked leaves rotation and position unchanged") {
    auto canOccupy = [](const std::array<CellPos, 4>& cells) {
        for (const auto& p : cells) {
            if (p.row < 0 || p.row >= ROWS || p.col < 0 || p.col >= COLS) return false;
        }
        return true;
    };
    tetris::ActivePiece p;
    p.shape = 4; // L rot0 最大列偏移 1，rot1 最大列偏移 2
    p.anchorCol = COLS - 2;
    const auto before = p.positions();
    CHECK_FALSE(p.tryRotate(canOccupy));
    CHECK_EQ(p.rotate, 0);
    CHECK_TRUE(p.positions() == before);
}

TEST_CASE("tetris_fixed/game lock delay 300ms and pause does not jump time") {
    TetrisCore game(makeConfig(1, SkillMode::Disabled, 1));
    const int shape = game.activeShape();
    const auto offs = tetris::shapeOffsets(shape, game.activeRotation());
    int maxOff = 0;
    for (auto& p : offs) maxOff = std::max(maxOff, p.row);
    game.placeActivePiece(0, shape, ROWS - 1 - maxOff, game.activeCol(), game.activeRotation(), game.activeColor());

    game.updateMs(200, {});
    CHECK_NEAR(game.lockElapsedMs(0), 200.0, 1e-6);
    // 外层暂停 10 秒不调用 update（这里直接不调用），恢复后只走恢复后的 dt
    game.updateMs(99, {});
    CHECK_NEAR(game.lockElapsedMs(0), 299.0, 1e-6);
    game.updateMs(1, {});
    CHECK_EQ(game.fixed().occupiedCount(), 4);
    CHECK_TRUE(game.hasActivePiece(0));
    CHECK_EQ(game.activeRow(0), 0);
}

TEST_CASE("tetris_fixed/game coop both slots lock same frame and P2 not skipped") {
    TetrisCore game(makeConfig(2, SkillMode::Disabled, 3));
    game.placeActivePiece(0, 1, ROWS - 1, 1);      // 横 I 在底部 (16,1..4)
    game.placeActivePiece(1, 0, ROWS - 2, 13);     // O 在 (15..16, 13..14)
    game.setSlotLockElapsedMs(0, tetris::LOCK_DELAY_MS);
    game.setSlotLockElapsedMs(1, tetris::LOCK_DELAY_MS);
    game.updateMs(1, makeInput());
    CHECK_EQ(game.fixed().occupiedCount(), 8);
    CHECK_TRUE(game.hasActivePiece(0));
    CHECK_TRUE(game.hasActivePiece(1));
    CHECK_EQ(game.activeRow(0), 0);

    // P1 悬空时，P2 自己正常落地锁定，P1 保持原位置不被重置
    TetrisCore game2(makeConfig(2, SkillMode::Disabled, 4));
    game2.placeActivePiece(0, 1, 4, 1);
    game2.placeActivePiece(1, 1, ROWS - 1, 12);
    game2.setSlotLockElapsedMs(1, tetris::LOCK_DELAY_MS);
    game2.updateMs(1, {});
    CHECK_EQ(game2.activeRow(0), 4);
    CHECK_EQ(game2.fixed().occupiedCount(), 4);
    CHECK_EQ(game2.activeRow(1), 0);
}

TEST_CASE("tetris_fixed/game full row scores once and clearing row not double scored") {
    TetrisCore game(makeConfig(1, SkillMode::Stored, 5));
    const int row = ROWS - 1;
    for (int c = 0; c < COLS - 4; ++c) game.setCell(row, c, 1);
    game.placeActivePiece(0, 1, row, COLS - 4); // 横 I 补齐最后 4 列
    game.updateMs(tetris::LOCK_DELAY_MS, {});
    CHECK_EQ(game.score(), 1);
    CHECK_EQ(game.skills(), 1);

    // 闪烁期间再锁一块，不把正在消除的同一行再计一次分
    game.placeActivePiece(0, 1, row - 1, 0);
    game.setSlotLockElapsedMs(0, tetris::LOCK_DELAY_MS);
    game.updateMs(1, {});
    CHECK_EQ(game.score(), 1);
}

TEST_CASE("tetris_fixed/game skill key edge triggered and pool never negative in coop") {
    const BoardConfig cfg = makeConfig(2, SkillMode::Stored, 6);
    TetrisCore game(cfg);
    game.setSkills(1);
    const int k0 = cfg.keys0[0], k1 = cfg.keys1[0]; // 40 (space) 与 49 (enter)
    game.updateMs(0, makeInput({k0, k1}, {k0, k1}));
    CHECK_EQ(game.skills(), 0);
    CHECK_TRUE(game.slotSkillArmed(0));
    CHECK_FALSE(game.slotSkillArmed(1));

    // 锁定已挂技能的块后生成新块，继续按住技能键（pressed 为空）不会自动挂到新块上
    game.setSkills(3);
    game.lockGroup(0);
    game.spawnMissing();
    game.updateMs(0, makeInput({k0}, {}));
    CHECK_FALSE(game.slotSkillArmed(0));
    CHECK_EQ(game.skills(), 3);

    TetrisCore game2(makeConfig(2, SkillMode::Stored, 8));
    game2.setSkills(2);
    game2.updateMs(0, makeInput({k0, k1}, {k0, k1}));
    CHECK_TRUE(game2.slotSkillArmed(0) && game2.slotSkillArmed(1));
    CHECK_EQ(game2.skills(), 0);
}

TEST_CASE("tetris_fixed/game locked piece uses its own shape for skill and also clears itself when armed") {
    TetrisCore game(makeConfig(1, SkillMode::Stored, 9));
    game.setCell(ROWS - 1, 0, 1); // far_bottom
    game.setCell(1, 0, 1);        // high_far
    game.placeActivePiece(0, 1, ROWS - 1, 12); // I 横条 shape=1 rot=0
    game.setSlotSkillArmed(0, true);
    game.setSlotLockElapsedMs(0, tetris::LOCK_DELAY_MS);
    game.updateMs(1, {});

    CHECK_TRUE(game.isBlinking(ROWS - 1, 0));  // 长条技能命中底部 3 层
    CHECK_FALSE(game.isBlinking(1, 0));        // 高处不误伤（没有串用其他形状技能）
    CHECK_EQ(game.score(), 0);                 // 纯技能消除不计分
    // 修后版保留特色：主动开启技能的方块自身 4 格也一起闪烁消除
    for (int c = 12; c <= 15; ++c) CHECK_TRUE(game.isBlinking(ROWS - 1, c));
}

TEST_CASE("tetris_fixed/skill masks square LJ T and center formulas exact") {
    // 方形：外扩 3 格矩形整圈含侧腰中部命中（不再只炸四角或排除自身外沿）
    const std::array<CellPos, 4> pieceSq{CellPos{5, 5}, CellPos{5, 6}, CellPos{6, 5}, CellPos{6, 6}};
    const std::vector<CellPos> boardSq = {{5, 5}, {5, 6}, {6, 5}, {6, 6}, {5, 2}, {6, 2}, {2, 5}, {9, 9}, {1, 5}};
    const auto sqHit = cellsToPairs(tetris::skillPositions(0, 0, pieceSq, boardSq));
    CHECK_TRUE(std::binary_search(sqHit.begin(), sqHit.end(), 5 * 100 + 2));
    CHECK_TRUE(std::binary_search(sqHit.begin(), sqHit.end(), 6 * 100 + 2));
    CHECK_TRUE(std::binary_search(sqHit.begin(), sqHit.end(), 2 * 100 + 5));
    CHECK_TRUE(std::binary_search(sqHit.begin(), sqHit.end(), 9 * 100 + 9)); // maxr+3=9 边界含在内
    CHECK_TRUE(!std::binary_search(sqHit.begin(), sqHit.end(), 1 * 100 + 5)); // row=1 < minr-3=2 范围外不命中

    // L / J 四个旋转方向射线互不串向
    const std::array<CellPos, 4> pieceL{CellPos{5, 10}, CellPos{6, 10}, CellPos{7, 10}, CellPos{7, 11}};
    const std::vector<CellPos> directional = {{6, 18}, {14, 10}, {6, 2}, {1, 10}};
    for (int shape : {4, 5}) {
        for (int rot = 0; rot < 4; ++rot) {
            const auto hits = cellsToPairs(tetris::skillPositions(shape, rot, pieceL, directional));
            CHECK_EQ(hits.size(), size_t{1});
            const CellPos expected = directional[rot];
            CHECK_EQ(hits[0], expected.row * 100 + expected.col);
        }
    }

    // T 中心 5 列：cols 9..13 命中，8 与 14 不命中
    std::vector<CellPos> tBoard;
    for (int c = 8; c <= 14; ++c) tBoard.push_back(CellPos{3, c});
    const std::array<CellPos, 4> pieceT{CellPos{5, 10}, CellPos{5, 11}, CellPos{5, 12}, CellPos{6, 11}};
    CHECK_EQ(cellsToPairs(tetris::skillPositions(6, 0, pieceT, tBoard)),
             std::vector<int>({309, 310, 311, 312, 313}));
}

TEST_CASE("tetris_fixed/input single fallback wasd enabled explicitly without battle cross-talk") {
    // 单人开启回退：默认配置方向键时按 A / W 也左移 / 旋转
    TetrisCore single(makeConfig(1, SkillMode::Disabled, 41, true));
    const int col0 = single.activeCol();
    const int rot0 = single.activeRotation();
    single.updateMs(0, makeInput({K_A}, {K_A}));
    CHECK_EQ(single.activeCol(), col0 - 1);
    single.updateMs(0, makeInput({K_W}, {K_W}));
    CHECK_TRUE(single.activeRotation() != rot0);

    // 限时对战右盘不开回退：配置方向键时按 WASD 不动
    BoardConfig rightCfg = makeConfig(1, SkillMode::Disabled, 42, false);
    rightCfg.keys0 = {K_ENTER, K_LEFT, K_RIGHT, K_UP, K_DOWN};
    TetrisCore battleRight(rightCfg);
    const int colR = battleRight.activeCol();
    battleRight.updateMs(0, makeInput({K_A}, {K_A}));
    CHECK_EQ(battleRight.activeCol(), colR);

    // 玩家把 W 改到左移时，W 不再作为旋转回退键触发旋转
    BoardConfig customCfg = makeConfig(1, SkillMode::Disabled, 43, true);
    customCfg.keys0 = {K_SPACE, K_W, K_D, K_UP, K_S}; // Left_Key 被改为 w
    TetrisCore custom(customCfg);
    const int c0 = custom.activeCol();
    const int r0 = custom.activeRotation();
    custom.updateMs(0, makeInput({K_W}, {K_W}));
    CHECK_EQ(custom.activeCol(), c0 - 1);
    CHECK_EQ(custom.activeRotation(), r0);
}

TEST_CASE("tetris_fixed/game zero skill points gives visible toast feedback") {
    TetrisCore game(makeConfig(1, SkillMode::Stored, 44, true));
    CHECK_EQ(game.skills(), 0);
    game.updateMs(0, makeInput({K_SPACE}, {K_SPACE}));
    CHECK_FALSE(game.skillArmed());
    CHECK_TRUE(game.toastTimerMs() > 0);
    CHECK_TRUE(game.toastText().find("技能点不足") != std::string::npos);

    game.updateMs(2000, {}); // 提示计时随模拟时间衰减归零
    CHECK_NEAR(game.toastTimerMs(), 0.0, 1e-9);
}

TEST_CASE("tetris_fixed/game compaction under falling piece lifts piece safely instead of overlapping") {
    TetrisCore game(makeConfig(1, SkillMode::Disabled, 11));
    // 让活动横条位于底行 row=16 cols 3..6（两侧底行留格支撑不重叠）
    game.placeActivePiece(0, 1, ROWS - 1, 3);
    // 上方幸存块 (10,3)，以及将被消除的满行 row=14、15
    game.setCell(10, 3, 4);
    for (int r : {ROWS - 3, ROWS - 2}) {
        for (int c = 0; c < COLS; ++c) game.setCell(r, c, 1);
    }
    std::vector<CellPos> clearPos;
    for (int r : {ROWS - 3, ROWS - 2})
        for (int c = 0; c < COLS; ++c) clearPos.push_back(CellPos{r, c});
    auto& fb = game.fixedMutable();
    fb.markPositions(clearPos);
    fb.updateMs(tetris::CLEAR_ANIMATION_MS - 1); // 推进到最后一毫秒前
    game.updateMs(1, {});

    CHECK_FALSE(game.isGameOver());
    CHECK_EQ(game.activeRow(0), ROWS - 2); // 被压实下落的 (10,3)->底行 顶起 1 行避让
    CHECK_TRUE(noOverlapWithFixed(game, game.activeCells(0)));
}

TEST_CASE("tetris_fixed/game top out ignores marked top blocks and spawn defers behind clearing blocks") {
    // _has_unmarked_top_block 对未标记与已标记顶行块的区别判定（对应 test_top_out_ignores_blocks_already_marked_to_clear）
    TetrisCore topProbe(makeConfig(1, SkillMode::Disabled, 12));
    for (int c = 0; c < 8; ++c) topProbe.setCell(0, c, 1);
    CHECK_TRUE(topProbe.hasUnmarkedTopBlock());
    topProbe.fixedMutable().markPositions(pairsToCells({{0, 0}})); // 部分标记后仍有未标记 -> 仍判顶出
    CHECK_TRUE(topProbe.hasUnmarkedTopBlock());
    std::vector<CellPos> eight;
    for (int c = 0; c < 8; ++c) eight.push_back(CellPos{0, c});
    topProbe.fixedMutable().markPositions(eight);
    CHECK_FALSE(topProbe.hasUnmarkedTopBlock());

    // 场景 1：未标记的顶行块挡住出生点 -> 立即顶出 spawn_blocked
    TetrisCore blocked(makeConfig(1, SkillMode::Disabled, 13));
    blocked.setCell(0, 10, 1); // shape=1 横条出生在 col 10..13
    CHECK_FALSE(blocked.spawnSlot(0, 1, 2));
    CHECK_EQ(blocked.end(), -1);
    CHECK_EQ(blocked.endReason(), std::string("spawn_blocked"));

    // 顶行已全部标记消除 -> 延迟生成（不判死，保留随机结果），压实后正常生成
    TetrisCore rescue(makeConfig(1, SkillMode::Disabled, 14));
    for (int c = 0; c < COLS; ++c) rescue.setCell(0, c, 1);
    std::vector<CellPos> row0;
    for (int c = 0; c < COLS; ++c) row0.push_back(CellPos{0, c});
    rescue.fixedMutable().markPositions(row0);
    // 已标记者不算未标记顶行障碍
    CHECK_FALSE(rescue.hasUnmarkedTopBlock());
    CHECK_FALSE(rescue.spawnSlot(0, 1, 3));
    CHECK_EQ(rescue.end(), 0);
    CHECK_FALSE(rescue.hasActivePiece(0)); // 延迟生成期间活动槽为空

    for (int i = 0; i < 10; ++i) rescue.updateMs(100, {});
    CHECK_EQ(rescue.end(), 0);
    CHECK_TRUE(rescue.hasActivePiece(0));
    CHECK_EQ(rescue.activeShape(0), 1); // 保留当初抽到的 shape=1
    CHECK_EQ(rescue.activeColor(0), 3); // 保留当初抽到的 color=3
    CHECK_EQ(rescue.fixed().occupiedCount(), 0);
}

TEST_CASE("tetris_fixed/battle judge timeout higher score wins and tie enters overtime") {
    BattleJudge judge(10);
    CHECK_EQ(judge.update(9900, 5, 2), std::string(""));
    CHECK_FALSE(judge.finished());
    CHECK_EQ(judge.remainingSeconds(), 1);
    CHECK_EQ(judge.update(100, 5, 2), std::string("p1"));
    CHECK_TRUE(judge.finished());
    CHECK_EQ(judge.statusText(), std::string("比赛结束"));

    BattleJudge tie(10);
    tie.update(100, 2, 2);
    CHECK_EQ(tie.statusText(), std::string("剩余时间：10s"));
    tie.update(10000, 2, 2); // 已超时但平分 -> 加时
    CHECK_EQ(tie.phaseName(), std::string("overtime"));
    CHECK_FALSE(tie.finished());
    CHECK_EQ(tie.statusText(), std::string("加时赛：最快得分的赢"));
    tie.update(30000, 2, 2); // 负剩余时间下也不会卡死或误判
    CHECK_FALSE(tie.finished());
    CHECK_EQ(tie.update(16, 2, 3), std::string("p2"));

    // 加时同帧双方都得分但总分不同：总分高者胜；总分相同则继续加时
    BattleJudge bothScore(5);
    bothScore.update(5000, 1, 1);
    CHECK_EQ(bothScore.phaseName(), std::string("overtime"));
    bothScore.update(16, 2, 2); // 双方都涨但总分仍平
    CHECK_FALSE(bothScore.finished());
    CHECK_EQ(bothScore.update(16, 4, 3), std::string("p1")); // P1 到 4 > P2 到 3
}

TEST_CASE("tetris_fixed/battle judge topout simultaneous topout and invalid time throws") {
    BattleJudge j1(30);
    CHECK_EQ(j1.update(16, 0, 0, true, false), std::string("p2"));
    BattleJudge j2(30);
    CHECK_EQ(j2.update(16, 0, 0, true, true), std::string("draw"));
    CHECK_THROWS_AS(BattleJudge(0), std::invalid_argument);
    CHECK_THROWS_AS(BattleJudge(-3), std::invalid_argument);

    // 加时可被暂停冻结：不调用 update 状态完全不变，恢复后得分判胜（对应修后版集成测试）
    TetrisCore g1(makeConfig(1, SkillMode::Disabled, 31));
    g1.setSkills(0);
    BattleJudge j3(2);
    j3.update(2000, g1.score(), 0);
    CHECK_EQ(j3.phaseName(), std::string("overtime"));
    const double snapElapsed = j3.elapsedMs();
    j3.update(0, 0, 0); // 模拟暂停不推进或 dt 为 0 都不改变结果
    CHECK_NEAR(j3.elapsedMs(), snapElapsed, 1e-6);
    CHECK_EQ(j3.update(16, 0, 1), std::string("p2"));
}

TEST_CASE("tetris_fixed/config crlf bom missing newline and atomic save preserve non-key lines") {
    const auto path = tempDataPath("crlf");
    std::string crlf;
    for (char ch : tetris::defaultDataText()) {
        if (ch == '\n') crlf += "\r\n";
        else crlf.push_back(ch);
    }
    while (!crlf.empty() && (crlf.back() == '\r' || crlf.back() == '\n')) crlf.pop_back();
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << "\xEF\xBB\xBF" << crlf; // UTF-8 BOM + CRLF + 无末尾换行
    }

    auto names = tetris::loadBindingNames(path.string());
    CHECK_EQ(names[0], std::string("space"));
    CHECK_EQ(names[6], std::string("a"));
    CHECK_EQ(names[10], std::string("enter"));

    names[6] = "z";
    tetris::saveBindingNames(names, path.string());
    const auto loaded = tetris::loadBindingNames(path.string());
    CHECK_EQ(loaded[6], std::string("z"));

    const std::string raw = [&]() {
        std::ifstream in(path, std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    }();
    CHECK_TRUE(raw.find("Block_height:32") != std::string::npos);
    CHECK_TRUE(raw.find("rownum:17") != std::string::npos);
    CHECK_TRUE(raw.find("\r\n") == std::string::npos); // 修后版统一以 LF 原子写出
    CHECK_TRUE(raw.back() == '\n');
    // 每个标签只出现一次（无重复追加）
    size_t firstPos = raw.find("Left_Key1:");
    size_t lastPos = raw.rfind("Left_Key1:");
    CHECK_EQ(firstPos, lastPos);

    std::error_code ec;
    std::filesystem::remove(path, ec);
    std::filesystem::remove(path.string() + ".tmp", ec);
}

TEST_CASE("tetris_fixed/config binding conflict scopes single vs coop groups") {
    auto names = tetris::defaultBindingNames();
    // 默认单人 index 0 (space) 与合作 index 5 (space) 不冲突（分属不同组）
    CHECK_EQ(tetris::findBindingConflict(names, 0), -1);
    CHECK_EQ(tetris::findBindingConflict(names, 5), -1);

    // 合作合并组 5..14 内部冲突：把 index 10 (P2 技能 enter) 改成 a (index 6)
    auto trial = names;
    trial[10] = "a";
    CHECK_EQ(tetris::findBindingConflict(trial, 10), 6);
    // 单人组 0..4 内部冲突：把 index 1 改成 space (index 0)
    trial = names;
    trial[1] = "space";
    CHECK_EQ(tetris::findBindingConflict(trial, 1), 0);
    CHECK_EQ(tetris::findBindingConflict(trial, -1), -1);
}

TEST_CASE("tetris_fixed/fuzz randomized invariants over single and coop boards") {
    // 对应修后版 test_randomized_fuzz_invariants：随机输入与随机 dt 长跑，验证核心不变量永不破坏。
    long long totalSteps = 0;
    int naturalTopouts = 0;
    for (int seed = 0; seed < 60; ++seed) {
        const int playernum = (seed % 2 == 1) ? 2 : 1;
        const SkillMode mode = static_cast<SkillMode>(seed % 3);
        TetrisCore game(makeConfig(playernum, mode, static_cast<uint32_t>(seed), playernum == 1));
        std::mt19937 rng(10000u + static_cast<uint32_t>(seed));
        std::vector<int> keysPool;
        for (int k : game.config().keys0) keysPool.push_back(k);
        if (playernum == 2) for (int k : game.config().keys1) keysPool.push_back(k);

        std::bitset<tetris::KEY_CAPACITY> held;
        for (int step = 0; step < 3000; ++step) {
            ++totalSteps;
            if (game.end() != 0) {
                ++naturalTopouts;
                break;
            }
            std::bitset<tetris::KEY_CAPACITY> pressed;
            if ((rng() % 100) < 22) {
                const int k = keysPool[rng() % keysPool.size()];
                if (!held.test(k)) pressed.set(k);
                held.set(k);
            }
            if ((rng() % 100) < 18 && held.any()) {
                // 随机松开一个当前按住的键
                std::vector<int> activeHeld;
                for (int k : keysPool) if (held.test(k)) activeHeld.push_back(k);
                for (int i = 0; i < tetris::KEY_CAPACITY; ++i)
                    if (held.test(i) && std::find(keysPool.begin(), keysPool.end(), i) == keysPool.end())
                        activeHeld.push_back(i);
                if (!activeHeld.empty()) held.reset(activeHeld[rng() % activeHeld.size()]);
            }
            KeyInputState input;
            input.held = held;
            input.pressed = pressed;
            const double dts[] = {0.0, 4.0, 16.0, 33.0, 50.0, 100.0};
            const double dt = dts[rng() % 6];
            game.updateMs(dt, input);

            CHECK_TRUE(game.skills() >= 0);
            CHECK_TRUE(game.score() >= 0);
            CHECK_TRUE(game.end() == 0 || game.end() == -1);

            // 固定格坐标唯一且在界内（用棋盘本身无重复下标 + 行列范围验证）
            std::set<int> fixedCoords;
            for (int r = 0; r < ROWS; ++r)
                for (int c = 0; c < COLS; ++c)
                    if (game.at(r, c) != tetris::EMPTY_CELL) fixedCoords.insert(r * COLS + c);

            for (int slot = 0; slot < playernum; ++slot) {
                if (!game.hasActivePiece(slot)) continue;
                const auto coords = game.activeCells(slot);
                std::set<int> uniq;
                for (const auto& p : coords) {
                    CHECK_TRUE(p.row >= 0 && p.row < ROWS && p.col >= 0 && p.col < COLS);
                    CHECK_TRUE(uniq.insert(p.row * COLS + p.col).second);
                    CHECK_TRUE(fixedCoords.count(p.row * COLS + p.col) == 0); // 活动块压进固定块
                }
            }
            if (game.hasActivePiece(0) && game.hasActivePiece(1)) {
                for (const auto& a : game.activeCells(0)) {
                    for (const auto& b : game.activeCells(1)) CHECK_FALSE(a == b); // 两个活动块重叠
                }
            }
        }
    }
    CHECK_TRUE(totalSteps > 10000);
    CHECK_TRUE(naturalTopouts > 0);
}
