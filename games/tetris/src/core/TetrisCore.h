#pragma once

#include <algorithm>
#include <array>
#include <bitset>
#include <cstdint>
#include <functional>
#include <optional>
#include <random>
#include <string>
#include <vector>

// 纯 C++ 规则核心：严格复刻工作区 tetris_fixed（Python 修复版）的 FixedBlockGroup / DropBlockGroup / Game 规则。
// 零 SDL / 零 ECS / 零第三方依赖；计时统一使用外部传入的 dt（暂停时由会话层不调用 update 自然冻结）。
// 坐标约定与原版/修后版一致：row=0 为最上面一行，row 增大向下；col 增大向右；空格为 EMPTY_CELL(-1)，颜色 0..4。
namespace tetris {

    constexpr int ROWS = 17;
    constexpr int COLS = 20;
    constexpr int COLOR_COUNT = 5; // PINK=0, RED=1, GREEN=2, BLUE=3, YELLOW=4
    constexpr int EMPTY_CELL = -1;
    constexpr int BOOM_RANGE = 3;

    constexpr double LOCK_DELAY_MS = 300.0;
    constexpr double DROP_INTERVAL_MS = 800.0;
    constexpr double SOFT_DROP_INTERVAL_MS = 30.0;
    constexpr double INPUT_REPEAT_MS = 80.0;
    constexpr double CLEAR_ANIMATION_MS = 1000.0;
    constexpr double BLINK_INTERVAL_MS = 100.0;
    constexpr double MAX_FRAME_MS = 100.0; // main.py begin_frame 对每帧 dt_ms 的上限截断（由会话层截断后传入）

    constexpr int KEY_CAPACITY = 512; // 键码位集容量，足以容纳 SDL_Scancode（0..511），核心本身不引用 SDL 类型

    struct CellPos {
        int row = 0;
        int col = 0;
        bool operator==(const CellPos&) const = default;
        bool operator<(const CellPos& o) const { return row < o.row || (row == o.row && col < o.col); }
    };

    // 对应修后版 main.py 的 InputState：全局按住键码集合与本帧刚按下键码集合。
    struct KeyInputState {
        std::bitset<KEY_CAPACITY> held;
        std::bitset<KEY_CAPACITY> pressed;
    };

    // 原版三种玩法模式：0 无技能、1 即时技能、2 存储技能。
    enum class SkillMode {
        Disabled = 0,
        Instant = 1,
        Stored = 2
    };

    struct BoardConfig {
        int playerCount = 1;                  // 1 = 单活动块；2 = 合作协同（共享棋盘与技能池的两个活动块）
        SkillMode mode = SkillMode::Disabled; // 对应 Game.mode（0/1/2）
        // 动作下标顺序与原版 keys 一致：[0]技能 [1]左移 [2]右移 [3]旋转 [4]软降；<0 表示未绑定。
        std::array<int, 5> keys0{-1, -1, -1, -1, -1};
        std::array<int, 5> keys1{-1, -1, -1, -1, -1}; // playerCount==2 时的第二槽键组
        bool allowInputFallback = false;              // 仅 playerCount==1 时真正生效（合作/对战强制关闭防串键）
        // 回退键候选（方向键与 WASD 双键候选，顺序 left/right/up/down）：会被本槽其他主键占用时不加入回退。
        std::array<int, 4> fallbackArrowKeys{-1, -1, -1, -1};
        std::array<int, 4> fallbackWasdKeys{-1, -1, -1, -1};
        uint32_t seed = 1;
    };

    // 返回指定形状与旋转的 4 个相对偏移（严格对应 const.py BLOCK_SHAPE）。
    std::array<CellPos, 4> shapeOffsets(int shape, int rotation);

    // 纯函数技能命中位置（对应修后版 game.skill_positions）：只返回棋盘内已存在的固定格坐标，不修改棋盘。
    std::vector<CellPos> skillPositions(int shape, int rotation, const std::array<CellPos, 4>& piecePositions,
                                        const std::vector<CellPos>& boardPositions);

    // 固定块集合（对应修后版 FixedBlockGroup）：
    // 整批 clearElapsedMs 计时满 1000ms 后一次性删除所有 blink 块并按列底部稳定压实；各块自身 blinkElapsedMs 决定闪烁相位。
    class FixedBoard {
    public:
        FixedBoard();

        struct Move {
            int col = 0;
            int fromRow = 0;
            int toRow = 0;
            int color = 0;
        };

        // 标记指定位置中尚未闪烁的固定格开始闪烁；返回新标记数量；有新标记且当前无批次计时时开启批次计时。
        int markPositions(const std::vector<CellPos>& positions);
        int markPositionsMask(const std::bitset<ROWS * COLS>& mask);

        // 推进闪烁计时；批次满 1.0s 时执行 dodelete 并返回删除块数，否则返回 0。
        int updateMs(double dtMs);
        int dodelete();

        [[nodiscard]] bool hasClearing() const { return m_hasClearBatch; }
        [[nodiscard]] double clearElapsedMs() const { return m_clearElapsedMs; }

        [[nodiscard]] int at(int row, int col) const;
        [[nodiscard]] bool isBlinking(int row, int col) const;
        // 对应 block.py draw：blink 且 tick = int(blinkElapsed // 100) 为奇数时不绘制；非闪烁块恒可见。
        [[nodiscard]] bool isCellVisible(int row, int col) const;
        [[nodiscard]] double blinkElapsedMs(int row, int col) const;

        [[nodiscard]] std::vector<CellPos> positions(bool excludeClearing = false) const;
        [[nodiscard]] int occupiedCount() const;

        // 测试/初始化直接布置固定格（不启动闪烁）；colorIndex<0 清空该格。
        void setCell(int row, int col, int colorIndex);
        void clear();

        // 最近一次 dodelete 产生的位置移动列表（fromRow->toRow 供表现层做插值滑动动画），每次 updateMs/dodelete 前刷新。
        [[nodiscard]] const std::vector<Move>& lastMoves() const { return m_lastMoves; }

    private:
        std::array<int, ROWS * COLS> m_grid{};
        std::array<bool, ROWS * COLS> m_blinking{};
        std::array<double, ROWS * COLS> m_blinkElapsed{};
        bool m_hasClearBatch = false;
        double m_clearElapsedMs = 0.0;
        std::vector<Move> m_lastMoves;
    };

    // 单个活动方块（对应修后版 DropBlockGroup 的移动/旋转/重力/锁定计时逻辑）。
    struct ActivePiece {
        using CanOccupyFn = std::function<bool(const std::array<CellPos, 4>&)>;

        int shape = 0;
        int rotate = 0;
        int color = 0;
        int anchorRow = 0;
        int anchorCol = 10;
        bool skill = false; // 是否已附魔技能（锁定触发时随技能消除）

        double dropElapsedMs = 0.0;
        double lockElapsedMs = 0.0;
        bool grounded = false;

        int activeDirection = 0; // 0 无方向、1 左优先、2 右
        bool rotateWasHeld = false;
        double leftRepeatMs = 0.0;
        double rightRepeatMs = 0.0;
        double rotateRepeatMs = 0.0;

        std::array<CellPos, 4> positions(int dr = 0, int dc = 0, int rotation = -1) const;
        bool tryMove(int dr, int dc, const CanOccupyFn& canOccupy);
        bool tryRotate(const CanOccupyFn& canOccupy);
        void updateMs(double dtMs, const CanOccupyFn& canOccupy,
                      const std::array<std::bitset<KEY_CAPACITY>, 5>& actionKeys,
                      const std::bitset<KEY_CAPACITY>& held,
                      const std::bitset<KEY_CAPACITY>& pressed);
    };

    // 一块棋盘的规则（对应修后版 Game）：支持单活动块（单人/对战中每个棋盘）或合作双活动块（共享棋盘与技能点池）。
    // end 语义与修后版一致：0 进行中，-1 已结束（top_row / spawn_blocked / overlap_top_out）；结束后 updateMs 直接返回。
    // 暂停语义与修后版 main.py 一致：外层暂停时不调用 update，所有闪烁、锁定、下落、提示计时自然冻结。
    class TetrisCore {
    public:
        explicit TetrisCore(const BoardConfig& config = {});

        void reset();                    // 使用新随机种子重开（保留配置）
        void reset(uint32_t seed);       // 使用指定种子确定性重开

        void update(double deltaTimeSeconds, const KeyInputState& input) {
            updateMs(std::max(0.0, deltaTimeSeconds) * 1000.0, input);
        }
        void updateMs(double dtMs, const KeyInputState& input);

        // 状态查询
        [[nodiscard]] int playerCount() const { return m_config.playerCount; }
        [[nodiscard]] SkillMode skillMode() const { return m_config.mode; }
        [[nodiscard]] int score() const { return m_score; }
        [[nodiscard]] int linesCleared() const { return m_linesCleared; }
        [[nodiscard]] int skills() const { return m_skills; }
        [[nodiscard]] int end() const { return m_end; }
        [[nodiscard]] bool isGameOver() const { return m_end != 0; }
        [[nodiscard]] const std::string& endReason() const { return m_endReason; }
        [[nodiscard]] const BoardConfig& config() const { return m_config; }
        [[nodiscard]] const std::string& toastText() const { return m_toastText; }
        [[nodiscard]] double toastTimerMs() const { return m_toastTimerMs; }

        // 固定棋盘访问
        [[nodiscard]] int at(int row, int col) const { return m_fixed.at(row, col); }
        [[nodiscard]] bool isBlinking(int row, int col) const { return m_fixed.isBlinking(row, col); }
        [[nodiscard]] bool isCellVisible(int row, int col) const { return m_fixed.isCellVisible(row, col); }
        [[nodiscard]] const FixedBoard& fixed() const { return m_fixed; }
        FixedBoard& fixedMutable() { return m_fixed; } // 测试布置闪烁用

        // 活动块查询（slot = 0 或 1，超出范围安全返回默认值）
        [[nodiscard]] bool hasActivePiece(int slot = 0) const;
        [[nodiscard]] bool slotSkillArmed(int slot = 0) const;
        [[nodiscard]] bool skillArmed() const { return slotSkillArmed(0); } // 单人别名
        [[nodiscard]] int activeShape(int slot = 0) const;
        [[nodiscard]] int activeRotation(int slot = 0) const;
        [[nodiscard]] int activeColor(int slot = 0) const;
        [[nodiscard]] int activeRow(int slot = 0) const;
        [[nodiscard]] int activeCol(int slot = 0) const;
        [[nodiscard]] double lockElapsedMs(int slot = 0) const;
        [[nodiscard]] bool isGrounded(int slot = 0) const;
        [[nodiscard]] std::array<CellPos, 4> activeCells(int slot = 0) const;
        [[nodiscard]] std::array<ActivePiece, 2> slotSnapshots() const; // 测试只读快照

        // 动作键位集合（含单人回退键排除规则），表现层调试或测试可用
        [[nodiscard]] const std::array<std::bitset<KEY_CAPACITY>, 5>& actionKeySets(int slot) const;

        // 测试/关卡布置接口（对应回归测试中的 place_active / setCell 等显式操作）
        void setCell(int row, int col, int colorIndex);
        void placeActivePiece(int slot, int shape, int anchorRow, int anchorCol, int rotation = 0, int color = 2);
        void setSlotSkillArmed(int slot, bool armed);
        void setSlotLockElapsedMs(int slot, double ms);
        void setSkills(int count); // 测试布置技能点数（非负）
        std::bitset<ROWS * COLS> clearMaskBits() const; // 当前正在闪烁的格子掩码

        // 与修后版 Game 对应的规则步骤（公开以便精确单测，与 game.py 私有方法同名语义）
        bool spawnSlot(int slot);
        bool spawnSlot(int slot, int shape, int color);
        void spawnMissing();
        bool hasUnmarkedTopBlock() const;
        bool liftActiveOutOfOverlap(int slot);
        void lockGroup(int slot);
        void triggerStoredSkillInput(const KeyInputState& input); // 存储技能按下沿与技能点池判定

    private:
        void buildActionKeySets();
        std::vector<CellPos> otherActivePositions(int slot) const;
        bool positionsFree(const std::array<CellPos, 4>& positions, const std::vector<CellPos>& extraBlocked) const;
        ActivePiece::CanOccupyFn canOccupyClosure(int slot) const;
        int spawnColumnFor(int slot) const;

        BoardConfig m_config;
        FixedBoard m_fixed;
        std::array<std::optional<ActivePiece>, 2> m_slots{};
        // 仅被待消除块挡住时延迟生成的随机结果（slot -> (shape,color)），保证压实后生成的还是当初抽到的块
        std::array<std::optional<std::pair<int, int>>, 2> m_pendingSpawns{};
        std::array<std::array<std::bitset<KEY_CAPACITY>, 5>, 2> m_actionKeySets{};

        int m_score = 0;
        int m_linesCleared = 0;
        int m_skills = 0;
        int m_end = 0;
        std::string m_endReason;
        std::string m_toastText;
        double m_toastTimerMs = 0.0;

        std::mt19937 m_rng;
    };

} // namespace tetris
