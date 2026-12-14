#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "trackfilter.hpp"

TEST_CASE("TrackFilter basic logic")
{
    TrackFilter filter(5.0, 50.0, 3);

    // First good fix kept
    CHECK(filter.add(47.5, 19.0, 10.0, 1000) == true);
    CHECK(filter.size() == 1);

    // Fix 2m away rejected (minStep = 5.0)
    // 0.00001 degrees lat is ~1.1m
    CHECK(filter.add(47.50002, 19.0, 10.0, 1001) == false);
    CHECK(filter.size() == 1);

    // Fix ~11m away kept
    CHECK(filter.add(47.5001, 19.0, 10.0, 1002) == true);
    CHECK(filter.size() == 2);

    // Accuracy 80 rejected (maxAcc = 50.0)
    CHECK(filter.add(47.5002, 19.0, 80.0, 1003) == false);
    CHECK(filter.size() == 2);

    // Accuracy -1 rejected
    CHECK(filter.add(47.5002, 19.0, -1.0, 1004) == false);
    CHECK(filter.size() == 2);

    // Third fix kept
    CHECK(filter.add(47.5002, 19.0, 10.0, 1005) == true);
    CHECK(filter.size() == 3);

    // 4th distinct fix rejected (maxPoints = 3)
    CHECK(filter.add(47.5003, 19.0, 10.0, 1006) == false);
    CHECK(filter.size() == 3);

    // clear() empties it
    filter.clear();
    CHECK(filter.size() == 0);
    CHECK(filter.lats() == 0);
}
