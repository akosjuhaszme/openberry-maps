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
