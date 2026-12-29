#include "keyslide.hpp"

namespace {
const float kThreshold = 60;    // px; the keyboard is 1440 px wide, a key about 140
const float kGain = 1.5f;       // the keyboard is only a third as high as the map
const long kStaleMs = 3000;     // a finger silent for this long has gone unreported
const long kPauseMs = 80;       // resting this long before lifting means no fling
}

KeySlide::KeySlide() :
    m_state(Idle), m_finger(0), m_down(0), m_x(0), m_y(0), m_ms(0), m_vx(0), m_vy(0)
{
}

KeySlide::Step KeySlide::finish(bool fling, long ms)
{
    Step s;
    if (m_state == Sliding) {
        s.action = End;
        if (fling && ms - m_ms <= kPauseMs) { s.vx = m_vx; s.vy = m_vy; }
    }
    return s;
}

KeySlide::Step KeySlide::touch(Phase phase, int finger, float x, float y, long ms)
{
    Step s;
    if (phase == Down) {
        const bool stale = m_down > 0 && ms - m_ms > kStaleMs;
        if (stale || m_down == 0) {
            s = finish(false, ms);
            m_down = 1;
            m_state = Waiting;
            m_finger = finger;
            m_x = x; m_y = y; m_ms = ms;
            m_vx = m_vy = 0;
        } else {
            s = finish(false, ms);
            ++m_down;
            m_state = Ignoring;
            m_ms = ms;
        }
        return s;
    }
    if (phase == Move) {
        if (finger != m_finger || (m_state != Waiting && m_state != Sliding)) {
            m_ms = ms;
            return s;
        }
        const float dx = x - m_x, dy = y - m_y;
        if (m_state == Waiting) {
            if (dx * dx + dy * dy < kThreshold * kThreshold) return s;
            // The way to the threshold is not made up for: no jump.
            m_state = Sliding;
            s.action = Start;
        } else {
            const long dt = ms > m_ms ? ms - m_ms : 1;
            s.action = Drag;
            s.dx = dx * kGain;
            s.dy = dy * kGain;
            m_vx = 0.6f * (s.dx / dt) + 0.4f * m_vx;
            m_vy = 0.6f * (s.dy / dt) + 0.4f * m_vy;
        }
        m_x = x; m_y = y; m_ms = ms;
        return s;
    }
    if (finger == m_finger || phase == Cancel) {
        s = finish(phase == Up, ms);
        m_state = Ignoring;
    }
    if (m_down > 0) --m_down;
    if (phase == Cancel) m_down = 0;
    if (m_down == 0) m_state = Idle;
    m_ms = ms;
    return s;
}
