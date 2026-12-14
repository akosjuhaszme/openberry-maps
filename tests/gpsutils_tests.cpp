#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "gpsutils.hpp"

#include <cmath>
#include <cstring>
#include <string>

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
