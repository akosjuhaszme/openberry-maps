#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "polyline6.hpp"

#include <cmath>
#include <cstddef>

namespace {
const char *kVector = "_izlhA~rlgdF_{geC~ywl@_kwzCn`{nI";  // Google vector at 1e6
}

TEST_CASE("decodes the documented Google vector at precision 6")
{
    double lats[10], lons[10];
    REQUIRE(Polyline6::decode(kVector, lats, lons, 10) == 3);
    CHECK(std::fabs(lats[0] - 38.5) < 1e-6);
    CHECK(std::fabs(lons[0] + 120.2) < 1e-6);
    CHECK(std::fabs(lats[1] - 40.7) < 1e-6);
    CHECK(std::fabs(lons[1] + 120.95) < 1e-6);
    CHECK(std::fabs(lats[2] - 43.252) < 1e-6);
    CHECK(std::fabs(lons[2] + 126.453) < 1e-6);
}

TEST_CASE("empty, malformed and truncated input")
{
    double lats[10], lons[10];
    CHECK(Polyline6::decode("", lats, lons, 10) == 0);
    CHECK(Polyline6::decode("!", lats, lons, 10) == Polyline6::kErrBadInput);
    CHECK(Polyline6::decode("_izlhA", lats, lons, 10) == Polyline6::kErrBadInput);  // lat only
    CHECK(Polyline6::decode("_izlh", lats, lons, 10) == Polyline6::kErrBadInput);   // cut mid-value
    CHECK(Polyline6::decode("________", lats, lons, 10) == Polyline6::kErrBadInput); // > 7 chars
}

TEST_CASE("argument and capacity checks")
{
    double lats[10], lons[10];
    CHECK(Polyline6::decode(kVector, lats, lons, 2) == Polyline6::kErrTooMany);
    CHECK(Polyline6::decode(NULL, lats, lons, 10) == Polyline6::kErrBadArgs);
    CHECK(Polyline6::decode(kVector, NULL, lons, 10) == Polyline6::kErrBadArgs);
    CHECK(Polyline6::decode(kVector, lats, lons, -1) == Polyline6::kErrBadArgs);
}
