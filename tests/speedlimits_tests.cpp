#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "speedlimits.hpp"

TEST_CASE("SpeedLimits basic functionality")
{
    SpeedLimits sl;
    CHECK(sl.limitAt(0) == 0);
    CHECK(sl.edgeCount() == 0);

    sl.addEdge(100.0, 50);
    sl.addEdge(200.0, 0);
    sl.addEdge(50.0, 90);

    CHECK(sl.edgeCount() == 3);
    CHECK(sl.limitAt(0) == 50);
    CHECK(sl.limitAt(99.9) == 50);
    CHECK(sl.limitAt(100.0) == 0);
    CHECK(sl.limitAt(150.0) == 0);
    CHECK(sl.limitAt(299.9) == 0);
    CHECK(sl.limitAt(300.0) == 90);
    CHECK(sl.limitAt(320.0) == 90);
    CHECK(sl.limitAt(349.9) == 90);
    
    // Out of bounds
    CHECK(sl.limitAt(-1.0) == 0);
    CHECK(sl.limitAt(350.0) == 0);
    CHECK(sl.limitAt(400.0) == 0);

    sl.clear();
    CHECK(sl.edgeCount() == 0);
    CHECK(sl.limitAt(50.0) == 0);
}

TEST_CASE("SpeedLimits::isOver")
{
    // Limit 50: tolerance is max(5, 5) = 5. Over at > 55.
    CHECK(SpeedLimits::isOver(55.0, 50) == false);
    CHECK(SpeedLimits::isOver(55.1, 50) == true);
    CHECK(SpeedLimits::isOver(56.0, 50) == true);

    // Limit 90: tolerance is max(5, 9) = 9. Over at > 99.
    CHECK(SpeedLimits::isOver(99.0, 90) == false);
    CHECK(SpeedLimits::isOver(99.1, 90) == true);
    CHECK(SpeedLimits::isOver(100.0, 90) == true);

    // Unknown limit
    CHECK(SpeedLimits::isOver(200.0, 0) == false);
    CHECK(SpeedLimits::isOver(200.0, -1) == false);
}
