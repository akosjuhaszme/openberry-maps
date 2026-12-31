#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "detourwatch.hpp"

TEST_CASE("asks at the third reroute within five minutes, once per trip")
{
    DetourWatch w;
    w.newTrip(-300);
    CHECK_FALSE(w.onReroute(0, true));
    CHECK_FALSE(w.onReroute(28, true));
    CHECK(w.onReroute(72, true));
    CHECK_FALSE(w.onReroute(83, true));
    w.newTrip(-300);
    CHECK_FALSE(w.onReroute(90, true));
    CHECK_FALSE(w.onReroute(95, true));
    CHECK(w.onReroute(100, true));
}

TEST_CASE("reroutes spread over a longer time do not count together")
{
    DetourWatch w;
    w.newTrip(-300);
    CHECK_FALSE(w.onReroute(0, true));
    CHECK_FALSE(w.onReroute(200, true));
    CHECK_FALSE(w.onReroute(301, true));
    CHECK(w.onReroute(400, true));      // 200, 301, 400
}

TEST_CASE("no question while the new route has no motorway")
{
    DetourWatch w;
    w.newTrip(-300);
    CHECK_FALSE(w.onReroute(0, true));
    CHECK_FALSE(w.onReroute(10, false));
    CHECK_FALSE(w.onReroute(20, false));
    CHECK(w.onReroute(30, true));
}

TEST_CASE("reroutes in the first five minutes of a trip do not count")
{
    DetourWatch w;
    w.newTrip(1000);
    CHECK_FALSE(w.onReroute(1031, true));
    CHECK_FALSE(w.onReroute(1052, true));
    CHECK_FALSE(w.onReroute(1277, true));
    CHECK_FALSE(w.onReroute(1352, true));
    CHECK_FALSE(w.onReroute(1363, true));
    CHECK(w.onReroute(1400, true));
}
