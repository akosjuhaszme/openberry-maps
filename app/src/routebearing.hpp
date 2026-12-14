#ifndef ROUTEBEARING_HPP_
#define ROUTEBEARING_HPP_

namespace RouteBearing {

// Bearing in degrees (0 = north, 90 = east, [0,360)) from the point at
// `progressM` metres along the polyline to the point at
// `progressM + lookAheadM` metres along it. Points are interpolated on the
// segments; both distances are clamped to [0, cum[n-1]].
// cum[i] = metres from the start to point i (cum[0] == 0, non-decreasing).
// Returns -1 when n < 2, the total length is 0, or both points coincide.
double ahead(const double *lats, const double *lons, const double *cum, int n,
             double progressM, double lookAheadM);

} // namespace RouteBearing

#endif /* ROUTEBEARING_HPP_ */
