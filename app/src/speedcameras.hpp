#ifndef SPEEDCAMERAS_HPP_
#define SPEEDCAMERAS_HPP_

#include <string>
#include <vector>

// Fixed speed cameras ahead of the driver (C++03, no Qt: tests/speedcameras_tests.cpp).
//
// Most cameras in OpenStreetMap have no direction, so what counts is whether we are
// about to drive past: along the route while guided, straight ahead otherwise.
class SpeedCameras
{
public:
    struct Camera
    {
        double lat, lon;
        int heading;        // of the traffic it watches, degrees; -1 = unknown
        int limit;          // km/h, 0 = unknown
    };

    SpeedCameras() : m_current(-1) {}

    // Lines of "lat;lon;heading;limit" (tools/cameras.py of osm-country-packs). Returns the number of cameras.
    int load(const std::string &csv);
    int count() const { return int(m_cameras.size()); }
    const Camera &camera(int i) const { return m_cameras[i]; }

    // The route being followed, with the metres from its start to each point; n = 0: none.
    void setRoute(const double *lats, const double *lons, const double *cumulative, int n);

    // How far ahead a camera is worth a warning at this speed (m/s): about 20 s.
    static double warnDistance(double speed);

    // The next camera ahead within the warning distance, -1 = none; *metres = how far.
    // progress: metres along the route, negative when not on it. heading: degrees.
    // The same camera is kept until it is passed, so the warning doesn't flicker.
    int ahead(double lat, double lon, double heading, double speed, double progress, double *metres);

private:
    struct OnRoute { int camera; double at; };

    bool watches(const Camera &c, double heading) const;

    std::vector<Camera> m_cameras;
    std::vector<OnRoute> m_onRoute;     // by distance from the start
    int m_current;
};

#endif /* SPEEDCAMERAS_HPP_ */
