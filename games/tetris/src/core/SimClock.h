#pragma once

#include <algorithm>

namespace tetris {

    // 可暂停、可停止的模拟计时器（对应修后版 clock.py MyClock，单位毫秒）：
    // 全部推进来自外部显式调用 updateMs(dtMs)，不读取系统时钟，暂停与系统时间调整都不会造成跳秒。
    class SimClock {
    public:
        void startrecord() {
            m_activeMs = 0.0;
            m_started = true;
            m_pause = false;
            m_stopped = false;
        }

        void pauserecord() {
            if (m_started && !m_stopped) m_pause = true;
        }

        void continuerecord() {
            if (m_started && !m_stopped) m_pause = false;
        }

        void stoprecord() {
            if (m_started) {
                m_stopped = true;
                m_pause = false;
            }
        }

        void update(double dtMs) {
            if (m_started && !m_pause && !m_stopped) {
                m_activeMs += std::max(0.0, dtMs);
            }
        }

        [[nodiscard]] long long getrecordms() const { return static_cast<long long>(m_activeMs); }
        [[nodiscard]] long long getrecordstime() const { return static_cast<long long>(m_activeMs / 1000.0); }
        [[nodiscard]] bool isPaused() const { return m_pause; }
        [[nodiscard]] bool isStopped() const { return m_stopped; }

    private:
        double m_activeMs = 0.0;
        bool m_started = false;
        bool m_pause = false;
        bool m_stopped = false;
    };

} // namespace tetris
