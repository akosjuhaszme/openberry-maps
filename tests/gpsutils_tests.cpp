#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "gpsutils.hpp"

#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace {
std::string fmt(double meters, int len = 32)
{
    char buf[32];
    GpsUtils::formatDistanceHu(meters, buf, len);
    return std::string(buf);
}
}

TEST_CASE("haversine Budapest - Debrecen")
{
    const double d = GpsUtils::haversineMeters(47.4979, 19.0402, 47.5316, 21.6273);
    CHECK(std::fabs(d - 194000.0) < 5000.0);
    CHECK(GpsUtils::haversineMeters(47.5, 19.0, 47.5, 19.0) == 0.0);
}

TEST_CASE("bearing and Hungarian compass points")
{
    const double b = GpsUtils::bearingDegrees(47.4979, 19.0402, 47.5316, 21.6273);
    CHECK(b >= 0.0);
    CHECK(b < 360.0);
    CHECK(std::string(GpsUtils::bearingToHungarian(b)) == "kelet");
    CHECK(std::fabs(GpsUtils::bearingDegrees(47.0, 19.0, 48.0, 19.0)) < 1e-9);
    CHECK(std::fabs(GpsUtils::bearingDegrees(48.0, 19.0, 47.0, 19.0) - 180.0) < 1e-9);

    CHECK(std::string(GpsUtils::bearingToHungarian(0.0)) == "észak");
    CHECK(std::string(GpsUtils::bearingToHungarian(350.0)) == "észak");
    CHECK(std::string(GpsUtils::bearingToHungarian(45.0)) == "északkelet");
    CHECK(std::string(GpsUtils::bearingToHungarian(225.0)) == "délnyugat");
    CHECK(std::string(GpsUtils::bearingToHungarian(-90.0)) == "nyugat");
    CHECK(std::string(GpsUtils::bearingToHungarian(720.0 + 180.0)) == "dél");
    const double nan = std::sqrt(-1.0);
    CHECK(std::string(GpsUtils::bearingToHungarian(nan)) == "ismeretlen");
}

TEST_CASE("Hungarian distance format")
{
    CHECK(fmt(0.0) == "0 m");
    CHECK(fmt(350.0) == "350 m");
    CHECK(fmt(999.4) == "999 m");
    CHECK(fmt(999.6) == "1,0 km");
    CHECK(fmt(1200.0) == "1,2 km");
    CHECK(fmt(194321.0) == "194,3 km");
    CHECK(fmt(-1.0) == "?");
    CHECK(fmt(std::sqrt(-1.0)) == "?");
    CHECK(fmt(1200.0, 4) == "1,2");  // truncated, still NUL-terminated
}

TEST_CASE("distance to polyline (off-route check)")
{
    const double lats[] = {47.5000, 47.5000, 47.5100};
    const double lons[] = {19.0000, 19.0100, 19.0100};
    int seg = -1;
    double pLat = 0.0, pLon = 0.0;

    double d = GpsUtils::distanceToPolylineMeters(47.5010, 19.0050, lats, lons, 3, &seg, &pLat, &pLon);
    CHECK(d > 100.0);
    CHECK(d < 125.0);  // about 111 m from the first segment
    CHECK(seg == 0);
    CHECK(std::fabs(pLat - 47.5000) < 1e-5);
    CHECK(std::fabs(pLon - 19.0050) < 1e-5);

    d = GpsUtils::distanceToPolylineMeters(47.5000, 19.0050, lats, lons, 3, &seg, &pLat, &pLon);
    CHECK(d < 0.01);  // on the route

    d = GpsUtils::distanceToPolylineMeters(47.5050, 19.0110, lats, lons, 3, &seg, 0, 0);
    CHECK(seg == 1);  // next to the second segment
    CHECK(std::fabs(d - 75.3) < 2.0);

    // Single point = point distance, close to haversine.
    d = GpsUtils::distanceToPolylineMeters(47.5010, 19.0, lats, lons, 1, &seg, 0, 0);
    CHECK(seg == 0);
    CHECK(std::fabs(d - GpsUtils::haversineMeters(47.5010, 19.0, 47.5, 19.0)) < 0.5);

    // Across the dateline.
    const double dlLats[] = {0.0, 0.0};
    const double dlLons[] = {179.99, -179.99};
    d = GpsUtils::distanceToPolylineMeters(0.001, 180.0, dlLats, dlLons, 2, &seg, &pLat, &pLon);
    CHECK(std::fabs(d - 111.2) < 1.0);
}

TEST_CASE("distance to polyline rejects bad input")
{
    const double lats[] = {47.5, 47.6};
    const double lons[] = {19.0, 19.1};
    const double nan = std::sqrt(-1.0);
    int seg = 5;
    CHECK(GpsUtils::distanceToPolylineMeters(47.5, 19.0, 0, lons, 2, &seg, 0, 0) == -1.0);
    CHECK(seg == -1);
    CHECK(GpsUtils::distanceToPolylineMeters(47.5, 19.0, lats, lons, 0, 0, 0, 0) == -1.0);
    CHECK(GpsUtils::distanceToPolylineMeters(nan, 19.0, lats, lons, 2, 0, 0, 0) == -1.0);
    CHECK(GpsUtils::distanceToPolylineMeters(90.0, 19.0, lats, lons, 2, 0, 0, 0) == -1.0);
    const double badLats[] = {47.5, 91.0};
    CHECK(GpsUtils::distanceToPolylineMeters(47.5, 19.0, badLats, lons, 2, 0, 0, 0) == -1.0);
}

TEST_CASE("Douglas-Peucker simplification")
{
    const double lats1[] = {47.5, 47.5, 47.5, 47.5};
    const double lons1[] = {19.0, 19.001, 19.002, 19.003};
    unsigned char keep[4];

    // Straight line: only the endpoints stay.
    CHECK(GpsUtils::simplifyDouglasPeucker(lats1, lons1, 4, 5.0, keep) == 2);
    CHECK(keep[0] == 1);
    CHECK(keep[1] == 0);
    CHECK(keep[2] == 0);
    CHECK(keep[3] == 1);

    // Zigzag: every corner matters.
    const double lats2[] = {47.5, 47.5, 47.51, 47.51};
    const double lons2[] = {19.0, 19.01, 19.01, 19.02};
    CHECK(GpsUtils::simplifyDouglasPeucker(lats2, lons2, 4, 10.0, keep) == 4);
    CHECK((keep[0] & keep[1] & keep[2] & keep[3]) == 1);

    // A 3 m wobble is dropped at 5 m tolerance, kept at 1 m.
    const double lats3[] = {47.5, 47.500027, 47.5};
    const double lons3[] = {19.0, 19.001, 19.002};
    CHECK(GpsUtils::simplifyDouglasPeucker(lats3, lons3, 3, 5.0, keep) == 2);
    CHECK(GpsUtils::simplifyDouglasPeucker(lats3, lons3, 3, 1.0, keep) == 3);

    unsigned char single[1];
    CHECK(GpsUtils::simplifyDouglasPeucker(lats1, lons1, 1, 5.0, single) == 1);
    CHECK(single[0] == 1);
    CHECK(GpsUtils::simplifyDouglasPeucker(lats1, lons1, 4, -1.0, keep) == -1);
    CHECK(GpsUtils::simplifyDouglasPeucker(lats1, lons1, 4, std::sqrt(-1.0), keep) == -1);
    CHECK(GpsUtils::simplifyDouglasPeucker(0, lons1, 4, 5.0, keep) == -1);
}

TEST_CASE("Douglas-Peucker on a long noisy route")
{
    const int n = 20000;
    std::vector<double> la(n), lo(n);
    std::vector<unsigned char> keep(n);
    for (int i = 0; i < n; ++i) {
        la[i] = 47.0 + i * 0.0001;
        lo[i] = 19.0 + ((i % 2) ? 0.0001 : 0.0);  // ~7.5 m sideways sawtooth
    }
    const int kept = GpsUtils::simplifyDouglasPeucker(&la[0], &lo[0], n, 1.0, &keep[0]);
    CHECK(kept == n);  // every tooth is above 1 m
    CHECK(GpsUtils::simplifyDouglasPeucker(&la[0], &lo[0], n, 50.0, &keep[0]) == 2);
}
