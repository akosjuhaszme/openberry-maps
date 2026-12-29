#ifndef KEYSLIDE_HPP_
#define KEYSLIDE_HPP_

// A finger sliding over the Passport's touch-sensitive keys, turned into map
// drags. Plain C++98 without Qt or Cascades (host tests).
//
// The keys are there to press, so a finger counts only once it has moved
// farther than one looking for its key, and only alone (two thumbs type).
class KeySlide
{
public:
    enum Phase { Down, Move, Up, Cancel };
    enum Action { None, Start, Drag, End };

    struct Step
    {
        Step() : action(None), dx(0), dy(0), vx(0), vy(0) {}
        Action action;
        float dx, dy;       // Start, Drag: screen pixels to move the map by
        float vx, vy;       // End: speed in px/ms, 0 = no fling
    };

    KeySlide();
    Step touch(Phase phase, int finger, float x, float y, long ms);

private:
    Step finish(bool fling, long ms);

    enum State { Idle, Waiting, Sliding, Ignoring };
    State m_state;
    int m_finger, m_down;       // the finger followed; how many are on the keys
    float m_x, m_y;
    long m_ms;
    float m_vx, m_vy;
};

#endif /* KEYSLIDE_HPP_ */
