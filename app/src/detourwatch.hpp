#ifndef DETOURWATCH_HPP_
#define DETOURWATCH_HPP_

// Notices a driver who keeps leaving a route that uses a motorway: they probably
// want another way, so guidance offers to avoid motorways, once per trip.
// Plain C++ so that it can be tested on the host (tests/detourwatch_tests.cpp).
class DetourWatch
{
public:
    DetourWatch() : m_start(0), m_n(0), m_asked(false) {}

    // Guidance to another destination starts. Leaving the route in the first minutes
    // is ordinary (own way out of town, even to that motorway) and does not count.
    void newTrip(double nowS) { m_start = nowS; m_n = 0; m_asked = false; }

    // A new route arrived because the driver had left the previous one.
    // nowS: seconds on any steady clock. True = ask now.
    bool onReroute(double nowS, bool usesMotorway)
    {
        if (nowS - m_start < kQuietS) return false;
        // Keeps the last kTimes moments, oldest first.
        if (m_n == kTimes) {
            for (int i = 1; i < kTimes; ++i) m_at[i - 1] = m_at[i];
            --m_n;
        }
        m_at[m_n++] = nowS;
        if (m_asked || !usesMotorway || m_n < kTimes || nowS - m_at[0] > kWindowS) return false;
        m_asked = true;
        return true;
    }

private:
    enum { kTimes = 3, kWindowS = 300, kQuietS = 300 };
    double m_start;
    double m_at[kTimes];
    int m_n;
    bool m_asked;
};

#endif /* DETOURWATCH_HPP_ */
