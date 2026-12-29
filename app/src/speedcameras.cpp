#include "speedcameras.hpp"
#include "gpsutils.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace {

const double kDeg = 3.14159265358979323846 / 180.0;
const double kRouteCorridorM = 25;      // camera to route: it stands at the roadside
const double kAheadCorridorM = 30;      // camera to the straight line ahead
const double kPassedM = 25;             // this close counts as passed
const double kSameHeading = 60;         // degrees

double angleBetween(double a, double b)
{
    double d = std::fabs(std::fmod(a - b, 360.0));
    return d > 180 ? 360 - d : d;
}

} // namespace

int SpeedCameras::load(const std::string &csv)
{
    m_cameras.clear();
    m_onRoute.clear();
    m_current = -1;
    std::string::size_type at = 0;
    while (at < csv.size()) {
        std::string::size_type end = csv.find('\n', at);
        if (end == std::string::npos) end = csv.size();
        const std::string line = csv.substr(at, end - at);
        at = end + 1;
        if (line.empty() || line[0] == '#') continue;
        std::string part[4];
        int n = 0;
        for (std::string::size_type i = 0; i < line.size() && n < 4; ++i) {
            if (line[i] == ';') ++n; else part[n] += line[i];
        }
        if (n != 3 || part[0].empty() || part[1].empty()) continue;
        Camera c;
        c.lat = std::atof(part[0].c_str());
        c.lon = std::atof(part[1].c_str());
        c.heading = part[2].empty() ? -1 : std::atoi(part[2].c_str()) % 360;
        c.limit = std::atoi(part[3].c_str());
        if (std::fabs(c.lat) > 85 || std::fabs(c.lon) > 180 || (c.lat == 0 && c.lon == 0)) continue;
        if (c.limit < 0 || c.limit > 200) c.limit = 0;
        m_cameras.push_back(c);
    }
    return count();
}

double SpeedCameras::warnDistance(double speed)
{
    return std::max(300.0, std::min(800.0, speed * 20));
}

bool SpeedCameras::watches(const Camera &c, double heading) const
{
    return c.heading < 0 || heading < 0 || angleBetween(c.heading, heading) <= kSameHeading;
}

void SpeedCameras::setRoute(const double *lats, const double *lons, const double *cum, int n)
{
    m_onRoute.clear();
    m_current = -1;
    for (int c = 0; c < count(); ++c) {
        const Camera &cam = m_cameras[c];
        const double mx = 111320.0 * std::cos(cam.lat * kDeg), my = 110540.0;
        // The route may come by several times: one entry for each pass.
        double best = kRouteCorridorM, bestAt = -1;
        for (int i = 0; i + 1 < n; ++i) {
            const double ay = (lats[i] - cam.lat) * my, by = (lats[i + 1] - cam.lat) * my;
            const double ax = (lons[i] - cam.lon) * mx, bx = (lons[i + 1] - cam.lon) * mx;
            const bool far = std::min(ay, by) > kRouteCorridorM || std::max(ay, by) < -kRouteCorridorM
                    || std::min(ax, bx) > kRouteCorridorM || std::max(ax, bx) < -kRouteCorridorM;
            if (!far) {
                const double dx = bx - ax, dy = by - ay, len2 = dx * dx + dy * dy;
                const double t = len2 > 0 ? std::max(0.0, std::min(1.0, -(ax * dx + ay * dy) / len2)) : 0;
                const double px = ax + t * dx, py = ay + t * dy, d = std::sqrt(px * px + py * py);
                double dir = std::atan2(dx, dy) / kDeg;
                if (dir < 0) dir += 360;
                if (d < best && (len2 == 0 || watches(cam, dir))) {
                    best = d;
                    bestAt = cum[i] + t * (cum[i + 1] - cum[i]);
                }
            }
            if (bestAt >= 0 && (i + 2 == n || cum[i + 1] - bestAt > 200)) {
                const OnRoute r = { c, bestAt };
                m_onRoute.push_back(r);
                best = kRouteCorridorM;
                bestAt = -1;
            }
        }
    }
    // Insertion sort: a handful of entries.
    for (std::vector<OnRoute>::size_type i = 1; i < m_onRoute.size(); ++i)
        for (std::vector<OnRoute>::size_type k = i; k > 0 && m_onRoute[k].at < m_onRoute[k - 1].at; --k)
            std::swap(m_onRoute[k], m_onRoute[k - 1]);
}

int SpeedCameras::ahead(double lat, double lon, double heading, double speed, double progress, double *metres)
{
    const double range = warnDistance(speed);
    int found = -1;
    double best = 0;
    if (progress >= 0) {
        for (std::vector<OnRoute>::size_type i = 0; i < m_onRoute.size(); ++i) {
            const double d = m_onRoute[i].at - progress;
            // A camera once announced stays until it is passed, also when braking.
            if (d <= 0 || d > (m_onRoute[i].camera == m_current ? 1000.0 : range)) continue;
            found = m_onRoute[i].camera;
            best = d;
            break;
        }
    } else if (heading >= 0) {
        for (int i = 0; i < count(); ++i) {
            const Camera &c = m_cameras[i];
            if (std::fabs(c.lat - lat) > 0.01 || std::fabs(c.lon - lon) > 0.02) continue;
            const double d = GpsUtils::haversineMeters(lat, lon, c.lat, c.lon);
            const bool current = i == m_current;
            if (d < kPassedM || d > (current ? 1000.0 : range) || !watches(c, heading)) continue;
            const double off = angleBetween(GpsUtils::bearingDegrees(lat, lon, c.lat, c.lon), heading);
            // The announced one may drift aside in a bend, but not fall behind.
            if (off > (current ? 60 : 45) || (!current && d * std::sin(off * kDeg) > kAheadCorridorM)) continue;
            if (found >= 0 && d >= best) continue;
            found = i;
            best = d;
        }
    }
    m_current = found;
    if (metres) *metres = best;
    return found;
}
