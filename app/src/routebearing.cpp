#include "routebearing.hpp"
#include "gpsutils.hpp"
#include <cmath>

namespace RouteBearing {

static bool pointAt(double dist, const double *lats, const double *lons, const double *cum, int n,
                    double *outLat, double *outLon)
{
    if (n < 1) return false;
    if (dist <= cum[0]) {
        *outLat = lats[0];
        *outLon = lons[0];
        return true;
    }
    if (dist >= cum[n - 1]) {
        *outLat = lats[n - 1];
        *outLon = lons[n - 1];
        return true;
    }

    for (int i = 0; i < n - 1; ++i) {
        if (dist >= cum[i] && dist <= cum[i + 1]) {
            double segLen = cum[i + 1] - cum[i];
            if (segLen < 1e-7) {
                *outLat = lats[i];
                *outLon = lons[i];
            } else {
                double t = (dist - cum[i]) / segLen;
                *outLat = lats[i] + t * (lats[i + 1] - lats[i]);
                *outLon = lons[i] + t * (lons[i + 1] - lons[i]);
            }
            return true;
        }
    }
    return false;
}

double ahead(const double *lats, const double *lons, const double *cum, int n,
             double progressM, double lookAheadM)
{
    if (n < 2 || cum[n - 1] <= 0) return -1.0;

    double lat1, lon1, lat2, lon2;
    if (!pointAt(progressM, lats, lons, cum, n, &lat1, &lon1)) return -1.0;
    if (!pointAt(progressM + lookAheadM, lats, lons, cum, n, &lat2, &lon2)) return -1.0;

    if (std::abs(lat1 - lat2) < 1e-9 && std::abs(lon1 - lon2) < 1e-9) {
        return -1.0;
    }

    return GpsUtils::bearingDegrees(lat1, lon1, lat2, lon2);
}

} // namespace RouteBearing
