#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "offroute.hpp"

TEST_CASE("three fixes in a row off the route ask for a new one, until it is reached again")
{
    OffRoute o;
    CHECK_FALSE(o.onFix(50, 5));
    CHECK_FALSE(o.onFix(50, 5));
    CHECK(o.onFix(50, 5));
    CHECK(o.lost());
    CHECK(o.onFix(80, 5));      // no answer yet (coverage gap): keep asking
    CHECK_FALSE(o.onFix(10, 5));
    CHECK_FALSE(o.lost());
    CHECK_FALSE(o.onFix(50, 5));
}

TEST_CASE("a single bad fix does not count")
{
    OffRoute o;
    o.onFix(50, 5);
    o.onFix(50, 5);
    o.onFix(20, 5);
    CHECK_FALSE(o.onFix(50, 5));
    CHECK_FALSE(o.onFix(50, 5));
}

TEST_CASE("a poor fix gets a wider limit")
{
    OffRoute o;
    for (int i = 0; i < 5; ++i) CHECK_FALSE(o.onFix(70, 40));
}

TEST_CASE("announced once per departure")
{
    OffRoute o;
    CHECK(o.announce());
    CHECK_FALSE(o.announce());
    o.onFix(5, 5);
    CHECK(o.announce());
}

TEST_CASE("arrival needs to be near the end and near the road")
{
    CHECK(OffRoute::arrived(10, 8, 5));
    CHECK(OffRoute::arrived(0, 50, 5));         // car park beside the road
    CHECK_FALSE(OffRoute::arrived(0, 300, 5));  // missed the last turn
    CHECK_FALSE(OffRoute::arrived(40, 5, 5));
}
