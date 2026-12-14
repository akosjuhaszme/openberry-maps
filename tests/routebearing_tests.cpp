#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "routebearing.hpp"
#include "gpsutils.hpp"
#include <cmath>
#include <vector>

TEST_CASE("RouteBearing::ahead basic directions")
{
    // Straight line north
    double lats[] = {47.0, 47.001, 47.002};
    double lons[] = {19.0, 19.0, 19.0};
    double cum[3];
    cum[0] = 0.0;
    cum[1] = GpsUtils::haversineMeters(lats[0], lons[0], lats[1], lons[1]);
    cum[2] = cum[1] + GpsUtils::haversineMeters(lats[1], lons[1], lats[2], lons[2]);

    double b = RouteBearing::ahead(lats, lons, cum, 3, 0.0, 50.0);
    // North is 0 or 360
    if (b > 180.0) b -= 360.0;
    CHECK(std::abs(b) < 1.0);

    // Straight line east
    double latsE[] = {47.0, 47.0, 47.0};
    double lonsE[] = {19.0, 19.001, 19.002};
    double cumE[3];
    cumE[0] = 0.0;
    cumE[1] = GpsUtils::haversineMeters(latsE[0], lonsE[0], latsE[1], lonsE[1]);
    cumE[2] = cumE[1] + GpsUtils::haversineMeters(latsE[1], lonsE[1], latsE[2], lonsE[2]);

    CHECK(std::abs(RouteBearing::ahead(latsE, lonsE, cumE, 3, 0.0, 50.0) - 90.0) < 1.0);
}

TEST_CASE("RouteBearing::ahead L shape")
{
    // (47.0,19.0) -> (47.0001,19.0) [~11m north] -> (47.0001,18.99) [west]
    double lats[] = {47.0, 47.0001, 47.0001};
    double lons[] = {19.0, 19.0, 18.99};
    double cum[3];
    cum[0] = 0.0;
    cum[1] = GpsUtils::haversineMeters(lats[0], lons[0], lats[1], lons[1]);
    cum[2] = cum[1] + GpsUtils::haversineMeters(lats[1], lons[1], lats[2], lons[2]);

    // ahead(..., 0, 30) -> looking from start towards a point on the second segment (west)
    // should be between 270 (W) and 360 (N)
    double b = RouteBearing::ahead(lats, lons, cum, 3, 0.0, 30.0);
    CHECK(b > 270.0);
    CHECK(b < 360.0);

    // ahead(..., 20, 30) -> both points on the second segment (west)
    CHECK(std::abs(RouteBearing::ahead(lats, lons, cum, 3, 20.0, 30.0) - 270.0) < 1.0);
}

TEST_CASE("RouteBearing::ahead edge cases")
{
    double lats[] = {47.0, 47.1};
    double lons[] = {19.0, 19.1};
    double cum[] = {0.0, 15000.0};

    // progress past the end
    CHECK(RouteBearing::ahead(lats, lons, cum, 2, 16000.0, 100.0) == -1.0);
    
    // n = 1
    CHECK(RouteBearing::ahead(lats, lons, cum, 1, 0.0, 100.0) == -1.0);

    // total length 0
    double cum0[] = {0.0, 0.0};
    CHECK(RouteBearing::ahead(lats, lons, cum0, 2, 0.0, 100.0) == -1.0);
}
