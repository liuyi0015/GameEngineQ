#pragma once

#include <string>
#include <utility>

namespace tetris {

    // 限时对战与加时判定器（严格复刻修后版 match.py BattleJudge）。
    // 阶段：timed -> overtime -> finished；outcome 为空表示未结束，否则为 "p1" / "p2" / "draw"。
    class BattleJudge {
    public:
        // keeptimeSeconds <= 0 时抛 std::invalid_argument（对应修后版 ValueError）。
        explicit BattleJudge(int keeptimeSeconds);

        // 返回当前 outcome（未结束返回空字符串）；与 Python update 返回 self.outcome 一致。
        std::string update(double dtMs, int score1, int score2, bool topout1 = false, bool topout2 = false);

        [[nodiscard]] bool finished() const { return !m_outcome.empty(); }
        [[nodiscard]] const std::string& outcome() const { return m_outcome; }
        [[nodiscard]] std::string phaseName() const; // "timed" / "overtime" / "finished"
        [[nodiscard]] double elapsedMs() const { return m_elapsedMs; }
        [[nodiscard]] double keeptimeMs() const { return m_keeptimeMs; }
        [[nodiscard]] int remainingSeconds() const;

        [[nodiscard]] std::string statusText() const; // "比赛结束" / "加时赛：最快得分的赢" / "剩余时间：Xs"

    private:
        std::string finish(const std::string& outcome);

        double m_keeptimeMs = 0.0;
        double m_elapsedMs = 0.0;
        enum class Phase { Timed, Overtime, Finished } m_phase = Phase::Timed;
        std::string m_outcome;
        std::pair<int, int> m_lastScores{0, 0};
    };

} // namespace tetris
