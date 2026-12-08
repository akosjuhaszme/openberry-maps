#include "lanes.hpp"

namespace Lanes {

bool use(int valid, int active)
{
    return valid != 0 || active != 0;
}

std::string iconName(int directions, int valid, int active)
{
    int mask = 0;
    if (active != 0) {
        mask = active;
    } else if (valid != 0) {
        mask = valid;
    } else {
        mask = directions;
    }

    if ((mask & 2) != 0) {
        return "STRAIGHT";
    } else if ((mask & 16) != 0) {
        return "SLIGHT_LEFT";
    } else if ((mask & 32) != 0) {
        return "SLIGHT_RIGHT";
    } else if ((mask & 8) != 0) {
        return "TURN_LEFT";
    } else if ((mask & 64) != 0) {
        return "TURN_RIGHT";
    } else if ((mask & 4) != 0) {
        return "SHARP_LEFT";
    } else if ((mask & 128) != 0) {
        return "SHARP_RIGHT";
    } else if ((mask & 256) != 0) {
        return "UTURN";
    }
    return "STRAIGHT";
}

} // namespace Lanes
