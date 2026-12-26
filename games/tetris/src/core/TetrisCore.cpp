#include "TetrisCore.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <utility>

namespace tetris {
    namespace {
        // 原版 const.py BLOCK_SHAPE 逐形状逐旋转偏移（每形状 4 槽，未用槽补 {0,0} 但只按 ROT_COUNTS 取用）。
        struct ShapeDef {
            int rotations;
            CellPos cells[4][4];
        };

        constexpr ShapeDef SHAPES[7] = {
            // 0 方形
            {1, {{{0, 0}, {0, 1}, {1, 0}, {1, 1}}, {{0, 0}}, {{0, 0}}, {{0, 0}}}},
            // 1 长条
            {2, {{{0, 0}, {0, 1}, {0, 2}, {0, 3}}, {{0, 0}, {1, 0}, {2, 0}, {3, 0}}, {{0, 0}}, {{0, 0}}}},
            // 2 Z 型
            {2, {{{0, 0}, {0, 1}, {1, 1}, {1, 2}}, {{0, 1}, {1, 0}, {1, 1}, {2, 0}}, {{0, 0}}, {{0, 0}}}},
            // 3 S 型
            {2, {{{0, 1}, {1, 0}, {1, 1}, {0, 2}}, {{0, 0}, {1, 0}, {1, 1}, {2, 1}}, {{0, 0}}, {{0, 0}}}},
            // 4 L 型
            {4, {{{0, 0}, {1, 0}, {2, 0}, {2, 1}}, {{1, 0}, {0, 0}, {0, 1}, {0, 2}},
                 {{0, 0}, {0, 1}, {1, 1}, {2, 1}}, {{0, 2}, {1, 0}, {1, 1}, {1, 2}}}},
            // 5 J 型
            {4, {{{0, 1}, {1, 1}, {2, 1}, {2, 0}}, {{0, 0}, {1, 0}, {1, 1}, {1, 2}},
                 {{0, 1}, {0, 0}, {1, 0}, {2, 0}}, {{0, 0}, {0, 1}, {0, 2}, {1, 2}}}},
            // 6 T 型
            {4, {{{0, 1}, {1, 0}, {1, 1}, {1, 2}}, {{0, 0}, {1, 0}, {2, 0}, {1, 1}},
                 {{0, 0}, {0, 1}, {0, 2}, {1, 1}}, {{0, 1}, {1, 0}, {1, 1}, {2, 1}}}},
        };

        constexpr int ROT_COUNTS[7] = {1, 2, 2, 2, 4, 4, 4};

        bool intersects(const std::bitset<KEY_CAPACITY>& a, const std::bitset<KEY_CAPACITY>& b) {
            return (a & b).any();
        }

        bool inBounds(int r, int c) {
            return r >= 0 && r < ROWS && c >= 0 && c < COLS;
        }
    }

    std::array<CellPos, 4> shapeOffsets(int shape, int rotation) {
        const int s = std::clamp(shape, 0, 6);
        const int rot = ((rotation % ROT_COUNTS[s]) + ROT_COUNTS[s]) % ROT_COUNTS[s];
        std::array<CellPos, 4> out{};
        for (int i = 0; i < 4; ++i) out[i] = SHAPES[s].cells[rot][i];
        return out;
    }

    std::vector<CellPos> skillPositions(int shape, int rotation, const std::array<CellPos, 4>& piecePositions,
                                        const std::vector<CellPos>& boardPositions) {
        int minr = ROWS, maxr = 0, minc = COLS, maxc = 0;
        for (const auto& p : piecePositions) {
            minr = std::min(minr, p.row);
            maxr = std::max(maxr, p.row);
            minc = std::min(minc, p.col);
            maxc = std::max(maxc, p.col);
        }
        const int rot = ((rotation % 4) + 4) % 4;
        std::vector<CellPos> result;
        for (const auto& pos : boardPositions) {
            const int r = pos.row, c = pos.col;
            bool hit = false;
            switch (shape) {
                case 0: // 方形：包围盒向外扩 BOOM_RANGE 的整片矩形内所有固定块（含自身，修后版覆盖侧腰）
                    hit = (r >= minr - BOOM_RANGE && r <= maxr + BOOM_RANGE &&
                           c >= minc - BOOM_RANGE && c <= maxc + BOOM_RANGE);
                    break;
                case 1: // 长条：最下方 3 层
                    hit = (r >= ROWS - 3);
                    break;
                case 2: // Z：右下斜劈
                    hit = (std::abs((c - r) - (minc - minr)) <= 2);
                    break;
                case 3: // S：左下斜劈
                    hit = (std::abs((c + r) - (minc + minr)) <= 2);
                    break;
                case 4:
                case 5: // L / J：修后版修正的 4 个方向（0右 1下 2左 3上）
                    if (rot == 0) hit = (r >= minr && r <= maxr && c >= minc);
                    else if (rot == 1) hit = (c >= minc && c <= maxc && r >= minr);
                    else if (rot == 2) hit = (r >= minr && r <= maxr && c <= maxc);
                    else hit = (c >= minc && c <= maxc && r <= maxr);
                    break;
                case 6: { // T：以落点横向中心竖劈 5 列 center_col=(minc+maxc)//2
                    const int centerCol = (minc + maxc) / 2;
                    hit = (c >= centerCol - 2 && c <= centerCol + 2);
                    break;
                }
                default:
                    break;
            }
            if (hit && inBounds(r, c)) result.push_back(pos);
        }
        return result;
    }

    // ================= FixedBoard =================

    FixedBoard::FixedBoard() {
        clear();
    }

    int FixedBoard::markPositions(const std::vector<CellPos>& positions) {
        std::bitset<ROWS * COLS> mask;
        for (const auto& p : positions) {
            if (inBounds(p.row, p.col)) mask.set(p.row * COLS + p.col);
        }
        return markPositionsMask(mask);
    }

    int FixedBoard::markPositionsMask(const std::bitset<ROWS * COLS>& mask) {
        int newlyMarked = 0;
        for (int r = 0; r < ROWS; ++r) {
            for (int c = 0; c < COLS; ++c) {
                const int idx = r * COLS + c;
                if (!mask[idx] || m_grid[idx] == EMPTY_CELL || m_blinking[idx]) continue;
                m_blinking[idx] = true;
                m_blinkElapsed[idx] = 0.0;
                ++newlyMarked;
            }
        }
        if (newlyMarked > 0 && !m_hasClearBatch) {
            m_clearElapsedMs = 0.0;
            m_hasClearBatch = true;
        }
        return newlyMarked;
    }

    int FixedBoard::updateMs(double dtMs) {
        m_lastMoves.clear();
        dtMs = std::max(0.0, dtMs);
        if (!m_hasClearBatch) {
            // 与修后版一致：若外部手动置了 blink 而批次未启动，补开批次计时
            bool anyBlink = false;
            for (bool b : m_blinking) {
                if (b) { anyBlink = true; break; }
            }
            if (!anyBlink) return 0;
            m_clearElapsedMs = 0.0;
            m_hasClearBatch = true;
        }

        m_clearElapsedMs += dtMs;
        for (int i = 0; i < ROWS * COLS; ++i) {
            if (m_blinking[i]) m_blinkElapsed[i] += dtMs;
        }
        if (m_clearElapsedMs + 1e-6 >= CLEAR_ANIMATION_MS) {
            return dodelete();
        }
        return 0;
    }

    int FixedBoard::dodelete() {
        m_lastMoves.clear();
        int removed = 0;
        for (bool b : m_blinking) {
            if (b) ++removed;
        }

        // 按列独立压实：幸存者按从上到下（row 升序）保持相对顺序落底
        for (int c = 0; c < COLS; ++c) {
            struct Kept {
                int fromRow;
                int color;
            };
            std::array<Kept, ROWS> kept{};
            int count = 0;
            for (int r = 0; r < ROWS; ++r) {
                const int idx = r * COLS + c;
                if (!m_blinking[idx] && m_grid[idx] != EMPTY_CELL) {
                    kept[count++] = Kept{r, m_grid[idx]};
                }
            }
            const int startRow = ROWS - count;
            for (int i = 0; i < count; ++i) {
                const int toRow = startRow + i;
                m_grid[toRow * COLS + c] = kept[i].color;
                if (kept[i].fromRow != toRow) {
                    m_lastMoves.push_back(Move{c, kept[i].fromRow, toRow, kept[i].color});
                }
            }
            for (int r = 0; r < startRow; ++r) {
                m_grid[r * COLS + c] = EMPTY_CELL;
            }
        }

        m_blinking.fill(false);
        m_blinkElapsed.fill(0.0);
        m_clearElapsedMs = 0.0;
        m_hasClearBatch = false;
        return removed;
    }

    int FixedBoard::at(int row, int col) const {
        if (!inBounds(row, col)) return EMPTY_CELL;
        return m_grid[row * COLS + col];
    }

    bool FixedBoard::isBlinking(int row, int col) const {
        if (!inBounds(row, col)) return false;
        return m_blinking[row * COLS + col];
    }

    bool FixedBoard::isCellVisible(int row, int col) const {
        if (!inBounds(row, col)) return false;
        const int idx = row * COLS + col;
        if (!m_blinking[idx]) return true;
        const int tick = static_cast<int>(m_blinkElapsed[idx] / BLINK_INTERVAL_MS);
        return (tick % 2) == 0;
    }

    double FixedBoard::blinkElapsedMs(int row, int col) const {
        if (!inBounds(row, col)) return 0.0;
        return m_blinkElapsed[row * COLS + col];
    }

    std::vector<CellPos> FixedBoard::positions(bool excludeClearing) const {
        std::vector<CellPos> out;
        for (int r = 0; r < ROWS; ++r) {
            for (int c = 0; c < COLS; ++c) {
                const int idx = r * COLS + c;
                if (m_grid[idx] == EMPTY_CELL) continue;
                if (excludeClearing && m_blinking[idx]) continue;
                out.push_back(CellPos{r, c});
            }
        }
        return out;
    }

    int FixedBoard::occupiedCount() const {
        int n = 0;
        for (int v : m_grid) {
            if (v != EMPTY_CELL) ++n;
        }
        return n;
    }

    void FixedBoard::setCell(int row, int col, int colorIndex) {
        if (!inBounds(row, col)) return;
        const int idx = row * COLS + col;
        m_grid[idx] = (colorIndex < 0) ? EMPTY_CELL : (colorIndex % COLOR_COUNT);
        m_blinking[idx] = false;
        m_blinkElapsed[idx] = 0.0;
    }

    void FixedBoard::clear() {
        m_grid.fill(EMPTY_CELL);
        m_blinking.fill(false);
        m_blinkElapsed.fill(0.0);
        m_hasClearBatch = false;
        m_clearElapsedMs = 0.0;
        m_lastMoves.clear();
    }

    // ================= ActivePiece =================

    std::array<CellPos, 4> ActivePiece::positions(int dr, int dc, int rotation) const {
        const int rot = rotation >= 0 ? rotation : rotate;
        const auto offs = shapeOffsets(shape, rot);
        std::array<CellPos, 4> out{};
        for (int i = 0; i < 4; ++i) {
            out[i] = CellPos{anchorRow + dr + offs[i].row, anchorCol + dc + offs[i].col};
        }
        return out;
    }

    bool ActivePiece::tryMove(int dr, int dc, const CanOccupyFn& canOccupy) {
        const auto target = positions(dr, dc);
        if (!canOccupy(target)) return false;
        anchorRow += dr;
        anchorCol += dc;
        return true;
    }

    bool ActivePiece::tryRotate(const CanOccupyFn& canOccupy) {
        const int nextRot = (rotate + 1) % ROT_COUNTS[std::clamp(shape, 0, 6)];
        if (!canOccupy(positions(0, 0, nextRot))) return false;
        rotate = nextRot;
        return true;
    }

    void ActivePiece::updateMs(double dtMs, const CanOccupyFn& canOccupy,
                               const std::array<std::bitset<KEY_CAPACITY>, 5>& actionKeys,
                               const std::bitset<KEY_CAPACITY>& held,
                               const std::bitset<KEY_CAPACITY>& pressed) {
        dtMs = std::max(0.0, dtMs);
        const auto& leftKeys = actionKeys[1];
        const auto& rightKeys = actionKeys[2];
        const auto& rotKeys = actionKeys[3];
        const auto& downKeys = actionKeys[4];

        const bool leftHeld = intersects(held, leftKeys);
        const bool rightHeld = intersects(held, rightKeys);

        // 左右同时按住保持左优先；换向或新按下立即响应一次，否则 80ms 周期重复（每帧上限 8 步）。
        int directionId = 0;
        bool dirPressed = false;
        if (leftHeld) {
            directionId = 1;
            dirPressed = intersects(pressed, leftKeys);
        } else if (rightHeld) {
            directionId = 2;
            dirPressed = intersects(pressed, rightKeys);
        }

        if (directionId == 0) {
            activeDirection = 0;
            leftRepeatMs = 0.0;
            rightRepeatMs = 0.0;
        } else {
            double& repeatMs = (directionId == 1 ? leftRepeatMs : rightRepeatMs);
            const int delta = (directionId == 1 ? -1 : 1);
            if (dirPressed || activeDirection != directionId) {
                tryMove(0, delta, canOccupy);
                repeatMs = 0.0;
            } else {
                double elapsed = repeatMs + dtMs;
                int steps = 0;
                while (elapsed >= INPUT_REPEAT_MS && steps < 8) {
                    tryMove(0, delta, canOccupy);
                    elapsed -= INPUT_REPEAT_MS;
                    ++steps;
                }
                repeatMs = elapsed;
            }
            activeDirection = directionId;
        }

        // 旋转：按下沿立即转 + 按住 80ms 重复（每帧上限 8 步）。
        const bool rotHeld = intersects(held, rotKeys);
        if (rotHeld) {
            if (intersects(pressed, rotKeys) || !rotateWasHeld) {
                tryRotate(canOccupy);
                rotateRepeatMs = 0.0;
            } else {
                rotateRepeatMs += dtMs;
                int steps = 0;
                while (rotateRepeatMs >= INPUT_REPEAT_MS && steps < 8) {
                    tryRotate(canOccupy);
                    rotateRepeatMs -= INPUT_REPEAT_MS;
                    ++steps;
                }
            }
        } else {
            rotateRepeatMs = 0.0;
        }
        rotateWasHeld = rotHeld;

        // 重力与软降：每帧最多消费 16 步，贴地失败时清零重力计时防攒跳。
        const double dropInterval = intersects(held, downKeys) ? SOFT_DROP_INTERVAL_MS : DROP_INTERVAL_MS;
        dropElapsedMs += dtMs;
        int steps = 0;
        while (dropElapsedMs >= dropInterval && steps < 16) {
            if (tryMove(1, 0, canOccupy)) {
                dropElapsedMs -= dropInterval;
            } else {
                dropElapsedMs = 0.0;
                break;
            }
            ++steps;
        }

        grounded = !canOccupy(positions(1, 0));
        if (grounded) lockElapsedMs += dtMs;
        else lockElapsedMs = 0.0;
    }

    // ================= TetrisCore（对应修后版 Game） =================

    TetrisCore::TetrisCore(const BoardConfig& config) : m_config(config) {
        if (m_config.playerCount != 1 && m_config.playerCount != 2) {
            throw std::invalid_argument("playernum 只能是 1 或 2");
        }
        const int m = static_cast<int>(m_config.mode);
        if (m < 0 || m > 2) {
            throw std::invalid_argument("mode 只能是 0、1 或 2");
        }
        buildActionKeySets();
        reset(m_config.seed);
    }

    void TetrisCore::buildActionKeySets() {
        m_actionKeySets = {};
        const bool useFallback = m_config.allowInputFallback && m_config.playerCount == 1; // 仅单人允许回退
        for (int slot = 0; slot < 2; ++slot) {
            const auto& keys = (slot == 0) ? m_config.keys0 : m_config.keys1;
            for (int i = 0; i < 5; ++i) {
                if (keys[i] >= 0 && keys[i] < KEY_CAPACITY) {
                    m_actionKeySets[slot][i].set(keys[i]);
                }
                if (!useFallback || i == 0) continue;
                // 候选回退键（方向键 + WASD）若已被本槽其他动作明确配置，则不作为本动作回退键
                const int k = i - 1; // 动作 1..4 对应方向下标 0..3
                const int candidates[2] = {m_config.fallbackArrowKeys[k], m_config.fallbackWasdKeys[k]};
                for (int cand : candidates) {
                    if (cand < 0 || cand >= KEY_CAPACITY) continue;
                    bool usedByOther = false;
                    for (int j = 0; j < 5; ++j) {
                        if (j != i && keys[j] == cand) {
                            usedByOther = true;
                            break;
                        }
                    }
                    if (!usedByOther) m_actionKeySets[slot][i].set(cand);
                }
            }
        }
    }

    void TetrisCore::reset() {
        std::random_device rd;
        reset((static_cast<uint32_t>(rd()) << 16) ^ static_cast<uint32_t>(rd()));
    }

    void TetrisCore::reset(uint32_t seed) {
        m_rng.seed(seed);
        m_config.seed = seed;
        m_fixed.clear();
        m_slots = {std::nullopt, std::nullopt};
        m_pendingSpawns = {std::nullopt, std::nullopt};
        m_score = 0;
        m_linesCleared = 0;
        m_skills = 0;
        m_end = 0;
        m_endReason.clear();
        m_toastText.clear();
        m_toastTimerMs = 0.0;
        spawnMissing();
    }

    int TetrisCore::spawnColumnFor(int slot) const {
        if (m_config.playerCount == 1) return COLS / 2;  // 10
        return (slot == 0) ? (COLS / 3) : (COLS * 2 / 3); // 合作：P1 6、P2 13
    }

    std::vector<CellPos> TetrisCore::otherActivePositions(int slot) const {
        std::vector<CellPos> out;
        for (int other = 0; other < m_config.playerCount; ++other) {
            if (other != slot && m_slots[other].has_value()) {
                const auto cells = m_slots[other]->positions();
                out.insert(out.end(), cells.begin(), cells.end());
            }
        }
        return out;
    }

    bool TetrisCore::positionsFree(const std::array<CellPos, 4>& positions,
                                   const std::vector<CellPos>& extraBlocked) const {
        for (const auto& p : positions) {
            if (!inBounds(p.row, p.col)) return false;
            if (m_fixed.at(p.row, p.col) != EMPTY_CELL) return false;
            for (const auto& b : extraBlocked) {
                if (b == p) return false;
            }
        }
        return true;
    }

    ActivePiece::CanOccupyFn TetrisCore::canOccupyClosure(int slot) const {
        // 与修后版 _can_occupy_closure 一致：以调用时刻的固定格（含闪烁块）和其他活动块位置做碰撞快照
        const auto fixedPos = m_fixed.positions(false);
        const auto otherPos = otherActivePositions(slot);
        return [fixedPos, otherPos](const std::array<CellPos, 4>& positions) {
            for (const auto& p : positions) {
                if (!inBounds(p.row, p.col)) return false;
                for (const auto& f : fixedPos) {
                    if (f == p) return false;
                }
                for (const auto& o : otherPos) {
                    if (o == p) return false;
                }
            }
            return true;
        };
    }

    bool TetrisCore::spawnSlot(int slot) {
        if (slot < 0 || slot >= m_config.playerCount) return false;
        if (m_pendingSpawns[slot].has_value()) {
            const auto pending = *m_pendingSpawns[slot];
            return spawnSlot(slot, pending.first, pending.second);
        }
        std::uniform_int_distribution<int> shapeDist(0, 6);
        std::uniform_int_distribution<int> colorDist(0, COLOR_COUNT - 1);
        return spawnSlot(slot, shapeDist(m_rng), colorDist(m_rng));
    }

    bool TetrisCore::spawnSlot(int slot, int shape, int color) {
        if (slot < 0 || slot >= m_config.playerCount) return false;
        const int s = std::clamp(shape, 0, 6);
        const int c = ((color % COLOR_COUNT) + COLOR_COUNT) % COLOR_COUNT;
        const int colOffset = spawnColumnFor(slot);

        ActivePiece piece;
        piece.shape = s;
        piece.color = c;
        piece.rotate = 0;
        piece.anchorRow = 0;
        piece.anchorCol = colOffset;
        piece.skill = false;

        const auto otherActive = otherActivePositions(slot);
        if (!positionsFree(piece.positions(), otherActive)) {
            // 只有“只被正在闪烁待消除的格子挡住”时才延迟生成（保留同一个 shape/color 待批次后重试）。
            // unmarkedBlockers = 非闪烁固定块位置 ∪ 其他活动块位置；目标格命中其中任何一个都说明不是纯临时遮挡。
            std::bitset<ROWS * COLS> unmarkedBlockers;
            for (const auto& f : m_fixed.positions(true)) unmarkedBlockers.set(f.row * COLS + f.col); // excludeClearing=true
            for (const auto& o : otherActive) {
                if (inBounds(o.row, o.col)) unmarkedBlockers.set(o.row * COLS + o.col);
            }
            bool onlyTemporaryOverlap = true;
            for (const auto& p : piece.positions()) {
                if (!inBounds(p.row, p.col) || unmarkedBlockers.test(p.row * COLS + p.col)) {
                    onlyTemporaryOverlap = false;
                    break;
                }
            }

            m_slots[slot].reset();
            if (onlyTemporaryOverlap) {
                m_pendingSpawns[slot] = std::make_pair(s, c);
                return false;
            }
            m_pendingSpawns[slot].reset();
            m_end = -1;
            m_endReason = "spawn_blocked";
            return false;
        }

        m_pendingSpawns[slot].reset();
        m_slots[slot] = piece;
        return true;
    }

    void TetrisCore::spawnMissing() {
        for (int slot = 0; slot < m_config.playerCount; ++slot) {
            if (m_end != 0) break;
            if (!m_slots[slot].has_value()) spawnSlot(slot);
        }
    }

    bool TetrisCore::hasUnmarkedTopBlock() const {
        for (int c = 0; c < COLS; ++c) {
            if (m_fixed.at(0, c) != EMPTY_CELL && !m_fixed.isBlinking(0, c)) return true;
        }
        return false;
    }

    bool TetrisCore::liftActiveOutOfOverlap(int slot) {
        if (slot < 0 || slot >= m_config.playerCount || !m_slots[slot].has_value()) return true;
        ActivePiece& group = *m_slots[slot];
        const auto fixedPos = m_fixed.positions(false);
        const auto otherPos = otherActivePositions(slot);
        for (int lift = 0; lift <= ROWS; ++lift) {
            const auto target = group.positions(-lift, 0);
            bool ok = true;
            for (const auto& p : target) {
                if (p.row < 0) { ok = false; break; }
                for (const auto& f : fixedPos) {
                    if (f == p) { ok = false; break; }
                }
                if (!ok) break;
                for (const auto& o : otherPos) {
                    if (o == p) { ok = false; break; }
                }
                if (!ok) break;
            }
            if (ok) {
                group.anchorRow -= lift;
                return true;
            }
        }
        m_end = -1;
        m_endReason = "overlap_top_out";
        return false;
    }

    void TetrisCore::lockGroup(int slot) {
        if (slot < 0 || slot >= m_config.playerCount || !m_slots[slot].has_value()) return;
        ActivePiece group = std::move(*m_slots[slot]);
        m_slots[slot].reset();

        const auto piecePositions = group.positions();
        for (const auto& p : piecePositions) {
            if (inBounds(p.row, p.col)) {
                // 锁定写入固定格（碰撞保证不与已有固定格重叠）
                m_fixed.setCell(p.row, p.col, group.color);
            }
        }

        // 自然满行统计：已参与闪烁消除的行（行内有 blink 块）不再重复计分/触发技能
        std::array<int, ROWS> rowCounts{};
        std::array<bool, ROWS> rowHasBlink{};
        for (int r = 0; r < ROWS; ++r) {
            for (int c = 0; c < COLS; ++c) {
                if (m_fixed.at(r, c) != EMPTY_CELL) ++rowCounts[r];
                if (m_fixed.isBlinking(r, c)) rowHasBlink[r] = true;
            }
        }

        std::bitset<ROWS * COLS> toClear;
        int fullCount = 0;
        for (int r = 0; r < ROWS; ++r) {
            if (rowCounts[r] == COLS && !rowHasBlink[r]) {
                ++fullCount;
                for (int c = 0; c < COLS; ++c) toClear.set(r * COLS + c);
            }
        }

        // 只有自然满行立即加分（技能消除不加）
        m_score += fullCount;
        m_linesCleared += fullCount;

        if (group.skill) {
            // 存储技能：主动开启技能的方块锁定后，自身 4 格也随技能一起闪烁消除（修后版保留的原版特色）
            const auto targets = skillPositions(group.shape, group.rotate, piecePositions, m_fixed.positions());
            for (const auto& p : targets) toClear.set(p.row * COLS + p.col);
            for (const auto& p : piecePositions) {
                if (inBounds(p.row, p.col)) toClear.set(p.row * COLS + p.col);
            }
        } else if (m_config.mode == SkillMode::Instant && fullCount > 0) {
            const auto targets = skillPositions(group.shape, group.rotate, piecePositions, m_fixed.positions());
            for (const auto& p : targets) toClear.set(p.row * COLS + p.col);
        }

        if (m_config.mode == SkillMode::Stored && fullCount > 0) {
            m_skills += fullCount;
        }

        m_fixed.markPositionsMask(toClear);

        // 顶行有未标记闪烁的块才立即判顶出；只被待消除块占据顶行不判死
        if (hasUnmarkedTopBlock()) {
            m_end = -1;
            m_endReason = "top_row";
        }
    }

    void TetrisCore::triggerStoredSkillInput(const KeyInputState& input) {
        if (m_config.mode != SkillMode::Stored) return;
        for (int slot = 0; slot < m_config.playerCount; ++slot) {
            if (!m_slots[slot].has_value()) continue;
            ActivePiece& group = *m_slots[slot];
            const bool skillPressed = intersects(input.pressed, m_actionKeySets[slot][0]);
            if (skillPressed && !group.skill) {
                if (m_skills > 0) {
                    group.skill = true;
                    --m_skills;
                    m_toastText = "技能已激活，锁定后触发";
                    m_toastTimerMs = 1200.0;
                } else if (m_toastTimerMs <= 0.0) {
                    m_toastText = "技能点不足：消行可积攒技能点";
                    m_toastTimerMs = 1500.0;
                }
            }
        }
    }

    void TetrisCore::updateMs(double dtMs, const KeyInputState& input) {
        if (m_end != 0) return; // 与修后版一致：结束后整个棋盘与闪烁冻结（结算图覆盖绘制）
        dtMs = std::max(0.0, dtMs);

        if (m_toastTimerMs > 0.0) {
            m_toastTimerMs = std::max(0.0, m_toastTimerMs - dtMs);
        }

        // 1. 先完成已到期的消除批次并压实；若有压实则抬升活动块避免固定块压进活动块体内。
        const int removed = m_fixed.updateMs(dtMs);
        if (removed > 0 && m_end == 0) {
            for (int slot = 0; slot < m_config.playerCount; ++slot) {
                if (m_slots[slot].has_value() && !liftActiveOutOfOverlap(slot)) {
                    return;
                }
            }
        }

        spawnMissing();
        if (m_end != 0) return;

        // 2. 存储技能按“按下沿”触发，每个槽独立判断（共享技能池，绝不扣成负数）。
        triggerStoredSkillInput(input);

        // 3. 各活动块独立移动、旋转、重力与锁定计时（同帧捕获碰撞闭包后依次更新，与修后版一致）。
        // 注意：修后版在循环内每次取 _can_occupy_closure(slot) 的当前棋盘状态；这里每个槽更新时重新构造闭包，
        // 因此先更新的槽位置变化会被后更新的槽实时看到。
        for (int slot = 0; slot < m_config.playerCount; ++slot) {
            if (m_slots[slot].has_value() && m_end == 0) {
                auto fn = canOccupyClosure(slot);
                m_slots[slot]->updateMs(dtMs, fn, m_actionKeySets[slot], input.held, input.pressed);
            }
        }

        // 4. 收集本帧达到锁定条件的所有槽后统一锁定（合作模式 P1 锁定不跳过 P2，同帧可双锁定）。
        std::vector<int> lockingSlots;
        for (int slot = 0; slot < m_config.playerCount; ++slot) {
            if (m_slots[slot].has_value() && m_slots[slot]->grounded &&
                m_slots[slot]->lockElapsedMs >= LOCK_DELAY_MS) {
                lockingSlots.push_back(slot);
            }
        }
        for (int slot : lockingSlots) {
            if (m_end != 0) break;
            lockGroup(slot);
        }

        if (m_end == 0) spawnMissing();
    }

    bool TetrisCore::hasActivePiece(int slot) const {
        return slot >= 0 && slot < 2 && m_slots[slot].has_value();
    }

    bool TetrisCore::slotSkillArmed(int slot) const {
        return hasActivePiece(slot) && m_slots[slot]->skill;
    }

    int TetrisCore::activeShape(int slot) const {
        return hasActivePiece(slot) ? m_slots[slot]->shape : -1;
    }

    int TetrisCore::activeRotation(int slot) const {
        return hasActivePiece(slot) ? m_slots[slot]->rotate : -1;
    }

    int TetrisCore::activeColor(int slot) const {
        return hasActivePiece(slot) ? m_slots[slot]->color : -1;
    }

    int TetrisCore::activeRow(int slot) const {
        return hasActivePiece(slot) ? m_slots[slot]->anchorRow : -1;
    }

    int TetrisCore::activeCol(int slot) const {
        return hasActivePiece(slot) ? m_slots[slot]->anchorCol : -1;
    }

    double TetrisCore::lockElapsedMs(int slot) const {
        return hasActivePiece(slot) ? m_slots[slot]->lockElapsedMs : 0.0;
    }

    bool TetrisCore::isGrounded(int slot) const {
        return hasActivePiece(slot) && m_slots[slot]->grounded;
    }

    std::array<CellPos, 4> TetrisCore::activeCells(int slot) const {
        if (!hasActivePiece(slot)) return {CellPos{-1, -1}, CellPos{-1, -1}, CellPos{-1, -1}, CellPos{-1, -1}};
        return m_slots[slot]->positions();
    }

    std::array<ActivePiece, 2> TetrisCore::slotSnapshots() const {
        return {m_slots[0].value_or(ActivePiece{}), m_slots[1].value_or(ActivePiece{})};
    }

    const std::array<std::bitset<KEY_CAPACITY>, 5>& TetrisCore::actionKeySets(int slot) const {
        const int s = (slot == 1 && m_config.playerCount == 2) ? 1 : 0;
        return m_actionKeySets[s];
    }

    void TetrisCore::setCell(int row, int col, int colorIndex) {
        m_fixed.setCell(row, col, colorIndex);
    }

    void TetrisCore::placeActivePiece(int slot, int shape, int anchorRow, int anchorCol, int rotation, int color) {
        if (slot < 0 || slot >= 2) return;
        ActivePiece piece;
        piece.shape = std::clamp(shape, 0, 6);
        piece.color = ((color % COLOR_COUNT) + COLOR_COUNT) % COLOR_COUNT;
        piece.anchorRow = anchorRow;
        piece.anchorCol = anchorCol;
        const int rotCount = (piece.shape == 0) ? 1 : ((piece.shape <= 3) ? 2 : 4);
        piece.rotate = ((rotation % rotCount) + rotCount) % rotCount;
        m_slots[slot] = piece;
    }

    void TetrisCore::setSlotSkillArmed(int slot, bool armed) {
        if (hasActivePiece(slot)) m_slots[slot]->skill = armed;
    }

    void TetrisCore::setSlotLockElapsedMs(int slot, double ms) {
        if (hasActivePiece(slot)) m_slots[slot]->lockElapsedMs = ms;
    }

    void TetrisCore::setSkills(int count) {
        m_skills = std::max(0, count);
    }

    std::bitset<ROWS * COLS> TetrisCore::clearMaskBits() const {
        std::bitset<ROWS * COLS> mask;
        for (int r = 0; r < ROWS; ++r) {
            for (int c = 0; c < COLS; ++c) {
                if (m_fixed.isBlinking(r, c)) mask.set(r * COLS + c);
            }
        }
        return mask;
    }

} // namespace tetris
