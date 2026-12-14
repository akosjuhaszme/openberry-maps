#ifndef POLYLINE6_HPP_
#define POLYLINE6_HPP_

// Qt-free, bounds-checked decoder for Valhalla encoded polylines (precision 6).
// C++03, no exceptions, no allocation. (polyline.hpp has the Qt variant that
// RouteClient uses today.)
namespace Polyline6 {

enum {
    kErrBadArgs = -1,   // NULL pointer or maxPts < 0
    kErrBadInput = -2,  // malformed/truncated string or coordinate out of range
    kErrTooMany = -3,   // more than maxPts points
    kErrOverflow = -4   // coordinate accumulator overflow
};

// Decodes s into lats[]/lons[] (degrees). Returns the number of points
// (>= 0) or one of the negative error codes above.
int decode(const char *s, double *lats, double *lons, int maxPts);

} // namespace Polyline6

#endif /* POLYLINE6_HPP_ */
