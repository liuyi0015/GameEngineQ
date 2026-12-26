#include "BattleJudge.h"

#include <cmath>
#include <stdexcept>

namespace tetris {

    BattleJudge::BattleJudge(int keeptimeSeconds) {
        if (keeptimeSeconds <= 0) {
            throw std::invalid_argument("对战时限必须是正整数秒");
        }
        m_keeptimeMs = static_cast<double>(keeptimeSeconds) * 1000.0;
    }

    std::string BattleJudge::finish(const std::string& outcome) {
        m_outcome = outcome;
        m_phase = Phase::Finished;
        return m_outcome;
    }

    int BattleJudge::remainingSeconds() const {
        const double remainingMs = m_keeptimeMs - m_elapsedMs > 0.0 ? m_keeptimeMs - m_elapsedMs : 0.0;
        return static_cast<int>(std::ceil(remainingMs / 1000.0 - 1e-9));
    }

    std::string BattleJudge::phaseName() const {
        switch (m_phase) {
            case Phase::Timed: return "timed";
            case Phase::Overtime: return "overtime";
            case Phase::Finished: return "finished";
        }
        return "finished";
    }

    std::string BattleJudge::update(double dtMs, int score1, int score2, bool topout1, bool topout2) {
        if (finished()) return m_outcome;

        m_elapsedMs += dtMs > 0.0 ? dtMs : 0.0;

        // 顶出棋盘立即判负；同帧双双顶出判平局。
        if (topout1 && topout2) return finish("draw");
        if (topout1) return finish("p2");
        if (topout2) return finish("p1");

        if (m_phase == Phase::Timed) {
            if (m_elapsedMs >= m_keeptimeMs) {
                if (score1 > score2) return finish("p1");
                if (score2 > score1) return finish("p2");
                m_phase = Phase::Overtime;
                m_lastScores = {score1, score2};
            }
        } else if (m_phase == Phase::Overtime) {
            const bool p1Scored = score1 > m_lastScores.first;
            const bool p2Scored = score2 > m_lastScores.second;
            m_lastScores = {score1, score2};
            if (p1Scored && !p2Scored) return finish("p1");
            if (p2Scored && !p1Scored) return finish("p2");
            if (p1Scored && p2Scored && score1 != score2) {
                return finish(score1 > score2 ? "p1" : "p2");
            }
        }
        return m_outcome;
    }

    std::string BattleJudge::statusText() const {
        if (finished()) return "比赛结束";
        if (m_phase == Phase::Overtime) return "加时赛：最快得分的赢";
        return "剩余时间：" + std::to_string(remainingSeconds()) + "s";
    }

} // namespace tetris
