#ifndef GPSUTILS_HPP_
#define GPSUTILS_HPP_

// GPS helper functions (C++03, no Qt, no exceptions).
namespace GpsUtils {

// Great-circle (haversine) distance between two WGS84 points, in metres.
double haversineMeters(double lat1, double lon1, double lat2, double lon2);

// Initial bearing from point 1 to point 2 in degrees, [0, 360).
// 0 = north, 90 = east, 180 = south, 270 = west.
double bearingDegrees(double lat1, double lon1, double lat2, double lon2);

// One of the 8 compass points: 0 = north, 1 = north-east ... 7 = north-west.
// Returns -1 for NaN or infinite input.
int compassPoint(double deg);

// Distance text into out (always NUL-terminated if outLen > 0), with the given
// decimal mark: 350 -> "350 m", 999.6 -> "1.0 km", 1200 -> "1.2 km", invalid -> "?".
void formatDistance(double meters, char decimalMark, char *out, int outLen);

// Shortest distance in metres from (lat, lon) to a polyline of n points
// (lats[i], lons[i]), using a local equirectangular projection around the
// query point (fine for off-route checks up to a few km). Handles the dateline.
// n == 1 gives the point distance. Optional outputs: the nearest segment index
// and the projected point. Returns -1.0 (outSegIndex -1) on NULL arrays,
// n < 1, invalid/NaN coordinates or a query at a pole.
double distanceToPolylineMeters(double lat, double lon,
                                const double *lats, const double *lons, int n,
                                int *outSegIndex, double *outProjLat, double *outProjLon);

// Douglas-Peucker simplification of a polyline (iterative, no recursion).
// Sets keep[i] = 1 for points to keep, 0 otherwise; endpoints are always kept.
// Returns the number of kept points, or -1 on NULL arrays, n <= 0, invalid
// coordinates or a negative/NaN/huge tolerance.
int simplifyDouglasPeucker(const double *lats, const double *lons, int n,
                           double toleranceMeters, unsigned char *keep);

} // namespace GpsUtils

#endif /* GPSUTILS_HPP_ */
