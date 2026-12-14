// OpenBerry Maps - GPS helper functions.
// Original version by Akos (written with M365 Copilot). This file is UTF-8.
#include "gpsutils.hpp"

#include <cmath>
#include <vector>

namespace {

const double kPi = 3.14159265358979323846;
const double kEarthRadiusM = 6371000.0;

double toRadians(double degrees) { return degrees * kPi / 180.0; }
double toDegrees(double radians) { return radians * 180.0 / kPi; }

bool validCoord(double lat, double lon)
{
    return lat >= -90.0 && lat <= 90.0 && lon >= -180.0 && lon <= 180.0;  // false for NaN
}

double wrapLon(double lon)
{
    while (lon > 180.0) lon -= 360.0;
    while (lon < -180.0) lon += 360.0;
    return lon;
}

// Appends one character; never writes past outLen.
void appendChar(char *out, int outLen, int *pos, char c)
{
    if (*pos < outLen - 1) {
        out[*pos] = c;
        ++(*pos);
        out[*pos] = '\0';
    }
}

void appendUnsigned(unsigned long value, char *out, int outLen, int *pos)
{
    char digits[32];
    int count = 0;
    do {
        digits[count++] = static_cast<char>('0' + value % 10);
        value /= 10;
    } while (value > 0);
    while (count > 0) {
        --count;
        appendChar(out, outLen, pos, digits[count]);
    }
}

struct Range {
    int first;
    int last;
};

double pointSegmentDistance2(double px, double py, double ax, double ay, double bx, double by)
{
    const double dx = bx - ax;
    const double dy = by - ay;
    const double len2 = dx * dx + dy * dy;
    double t = 0.0;
    if (len2 > 0.0) {
        t = ((px - ax) * dx + (py - ay) * dy) / len2;
        if (t < 0.0) t = 0.0;
        if (t > 1.0) t = 1.0;
    }
    const double ex = px - (ax + t * dx);
    const double ey = py - (ay + t * dy);
    return ex * ex + ey * ey;
}

} // namespace

namespace GpsUtils {

double haversineMeters(double lat1, double lon1, double lat2, double lon2)
{
    const double phi1 = toRadians(lat1);
    const double phi2 = toRadians(lat2);
    const double sinPhi = std::sin(toRadians(lat2 - lat1) / 2.0);
    const double sinLambda = std::sin(toRadians(lon2 - lon1) / 2.0);

    double a = sinPhi * sinPhi + std::cos(phi1) * std::cos(phi2) * sinLambda * sinLambda;
    // Guard against floating-point rounding.
    if (a < 0.0) a = 0.0;
    if (a > 1.0) a = 1.0;

    return kEarthRadiusM * 2.0 * std::atan2(std::sqrt(a), std::sqrt(1.0 - a));
}

double bearingDegrees(double lat1, double lon1, double lat2, double lon2)
{
    const double phi1 = toRadians(lat1);
    const double phi2 = toRadians(lat2);
    const double dLambda = toRadians(lon2 - lon1);

    const double y = std::sin(dLambda) * std::cos(phi2);
    const double x = std::cos(phi1) * std::sin(phi2) - std::sin(phi1) * std::cos(phi2) * std::cos(dLambda);

    double bearing = toDegrees(std::atan2(y, x));
    if (bearing < 0.0) bearing += 360.0;
    if (bearing >= 360.0) bearing -= 360.0;
    return bearing;
}

const char *bearingToHungarian(double deg)
{
    static const char *const directions[8] = {
        "észak", "északkelet", "kelet", "délkelet",
        "dél", "délnyugat", "nyugat", "északnyugat"
    };

    if (!(deg >= 0.0 && deg < 360.0)) {
        if (deg != deg || deg > 1.0e300 || deg < -1.0e300)
            return "ismeretlen";
        deg = std::fmod(deg, 360.0);
        if (deg < 0.0) deg += 360.0;
    }
    return directions[static_cast<int>((deg + 22.5) / 45.0) % 8];
}

void formatDistanceHu(double meters, char *out, int outLen)
{
    if (out == 0 || outLen <= 0)
        return;
    out[0] = '\0';
    int pos = 0;

    if (!(meters >= 0.0) || meters > 1.0e15) {
        appendChar(out, outLen, &pos, '?');
        return;
    }

    // Decide on the rounded value, so 999.6 m becomes "1,0 km", not "1000 m".
    const unsigned long roundedM = static_cast<unsigned long>(meters + 0.5);
    if (roundedM < 1000) {
        appendUnsigned(roundedM, out, outLen, &pos);
        appendChar(out, outLen, &pos, ' ');
        appendChar(out, outLen, &pos, 'm');
        return;
    }

    // Kilometres with one decimal (Hungarian decimal comma).
    const unsigned long tenths = static_cast<unsigned long>(meters / 100.0 + 0.5);
    appendUnsigned(tenths / 10, out, outLen, &pos);
    appendChar(out, outLen, &pos, ',');
    appendChar(out, outLen, &pos, static_cast<char>('0' + tenths % 10));
    appendChar(out, outLen, &pos, ' ');
    appendChar(out, outLen, &pos, 'k');
    appendChar(out, outLen, &pos, 'm');
}

double distanceToPolylineMeters(double lat, double lon,
                                const double *lats, const double *lons, int n,
                                int *outSegIndex, double *outProjLat, double *outProjLon)
{
    if (outSegIndex) *outSegIndex = -1;
    if (outProjLat) *outProjLat = 0.0;
    if (outProjLon) *outProjLon = 0.0;

    if (!lats || !lons || n < 1 || !validCoord(lat, lon))
        return -1.0;
    for (int i = 0; i < n; ++i) {
        if (!validCoord(lats[i], lons[i]))
            return -1.0;
    }

    const double cosLat = std::cos(toRadians(lat));
    if (std::fabs(cosLat) < 1e-12)
        return -1.0;

    double bestDist2 = 1e300;
    int bestIndex = -1;
    double bestLat = 0.0;
    double bestLon = 0.0;

    // A single point is treated as a zero-length segment.
    const int segments = n > 1 ? n - 1 : 1;
    for (int i = 0; i < segments; ++i) {
        const int j = n > 1 ? i + 1 : i;

        // Longitudes relative to the query point; keep both ends on the same
        // side of the dateline.
        const double lonA = wrapLon(lons[i] - lon);
        double lonB = wrapLon(lons[j] - lon);
        while (lonB - lonA > 180.0) lonB -= 360.0;
        while (lonB - lonA < -180.0) lonB += 360.0;

        const double ax = kEarthRadiusM * toRadians(lonA) * cosLat;
        const double ay = kEarthRadiusM * toRadians(lats[i] - lat);
        const double bx = kEarthRadiusM * toRadians(lonB) * cosLat;
        const double by = kEarthRadiusM * toRadians(lats[j] - lat);

        const double dx = bx - ax;
        const double dy = by - ay;
        const double len2 = dx * dx + dy * dy;

        double t = 0.0;
        if (len2 > 0.0) {
            t = -(ax * dx + ay * dy) / len2;
            if (t < 0.0) t = 0.0;
            if (t > 1.0) t = 1.0;
        }

        const double px = ax + t * dx;
        const double py = ay + t * dy;
        const double dist2 = px * px + py * py;
        if (dist2 < bestDist2) {
            bestDist2 = dist2;
            bestIndex = i;
            bestLat = lat + toDegrees(py / kEarthRadiusM);
            bestLon = wrapLon(lon + toDegrees(px / (kEarthRadiusM * cosLat)));
        }
    }

    if (outSegIndex) *outSegIndex = bestIndex;
    if (outProjLat) *outProjLat = bestLat;
    if (outProjLon) *outProjLon = bestLon;
    return std::sqrt(bestDist2);
}

int simplifyDouglasPeucker(const double *lats, const double *lons, int n,
                           double toleranceMeters, unsigned char *keep)
{
    if (!lats || !lons || !keep || n <= 0 ||
        !(toleranceMeters >= 0.0 && toleranceMeters < 1e100))
        return -1;

    for (int i = 0; i < n; ++i) {
        if (!validCoord(lats[i], lons[i]))
            return -1;
    }
    for (int i = 0; i < n; ++i)
        keep[i] = 0;

    keep[0] = 1;
    if (n == 1)
        return 1;
    keep[n - 1] = 1;

    // Ranges on the stack never overlap, so it holds at most n - 1 entries:
    // no overflow case, unlike a fixed-size array.
    std::vector<Range> stack;
    stack.reserve(64);
    Range whole;
    whole.first = 0;
    whole.last = n - 1;
    stack.push_back(whole);

    int count = 2;
    const double tolerance2 = toleranceMeters * toleranceMeters;
    const double scaleY = kEarthRadiusM * kPi / 180.0;

    while (!stack.empty()) {
        const Range r = stack.back();
        stack.pop_back();
        if (r.last - r.first <= 1)
            continue;

        // Local plane projection around this section.
        const double refLat = (lats[r.first] + lats[r.last]) * 0.5;
        const double scaleX = scaleY * std::cos(toRadians(refLat));
        const double bx = (lons[r.last] - lons[r.first]) * scaleX;
        const double by = (lats[r.last] - lats[r.first]) * scaleY;

        double maxDist2 = -1.0;
        int maxIndex = -1;
        for (int i = r.first + 1; i < r.last; ++i) {
            const double px = (lons[i] - lons[r.first]) * scaleX;
            const double py = (lats[i] - lats[r.first]) * scaleY;
            const double d2 = pointSegmentDistance2(px, py, 0.0, 0.0, bx, by);
            if (d2 > maxDist2) {
                maxDist2 = d2;
                maxIndex = i;
            }
        }

        if (maxIndex >= 0 && maxDist2 > tolerance2) {
            keep[maxIndex] = 1;
            ++count;
            Range left;
            left.first = r.first;
            left.last = maxIndex;
            Range right;
            right.first = maxIndex;
            right.last = r.last;
            stack.push_back(left);
            stack.push_back(right);
        }
    }
    return count;
}

} // namespace GpsUtils
