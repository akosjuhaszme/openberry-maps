#ifndef LANES_HPP_
#define LANES_HPP_
#include <string>
namespace Lanes {
// Icon name (file in app/assets/maneuvers/ without .png) for one Valhalla lane.
// directions/valid/active are Valhalla bitmasks; 0 = field missing.
std::string iconName(int directions, int valid, int active);
// True if the lane is to be used: valid != 0 || active != 0.
bool use(int valid, int active);
}
#endif
