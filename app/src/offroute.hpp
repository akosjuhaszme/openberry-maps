#ifndef OFFROUTE_HPP_
#define OFFROUTE_HPP_

// Decides from GPS fixes when the user has left the route, and when a trip is over.
// Plain C++ so that it can be tested on the host (tests/offroute_tests.cpp).
class OffRoute
{
public:
    OffRoute() : m_count(0), m_lost(false), m_announced(false) {}

    // Back to "on the route": a new trip or a new geometry.
    void reset() { m_count = 0; m_lost = false; m_announced = false; }

    // Feeds one reliable fix, offM metres away from the route. True = ask for a new
    // route now; stays true on later fixes until the route is reached again or replaced
    // (the caller limits how often it really asks).
    bool onFix(double offM, double accuracyM)
    {
        if (offM <= limit(35.0, accuracyM)) {
            reset();
            return false;
        }
        if (!m_lost && ++m_count >= 3) m_lost = true;
        return m_lost;
    }

    bool lost() const { return m_lost; }

    // "Recalculating" is said once each time the route is left, not at every retry.
    bool announce()
    {
        if (m_announced) return false;
        m_announced = true;
        return true;
    }

    // The end of the route is the nearest point of it also for someone who missed the
    // last turn and is far away, so being near the end is not enough.
    static bool arrived(double remainingM, double offM, double accuracyM)
    {
        return remainingM < 25.0 && offM <= limit(60.0, accuracyM);
    }

private:
    static double limit(double metres, double accuracyM)
    {
        return 2.0 * accuracyM > metres ? 2.0 * accuracyM : metres;
    }

    int m_count;
    bool m_lost;
    bool m_announced;
};

#endif /* OFFROUTE_HPP_ */
