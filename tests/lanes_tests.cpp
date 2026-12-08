#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "lanes.hpp"

TEST_CASE("use helper")
{
    CHECK(Lanes::use(0, 0) == false);
    CHECK(Lanes::use(1, 0) == true);
    CHECK(Lanes::use(0, 1) == true);
    CHECK(Lanes::use(1, 1) == true);
}

TEST_CASE("iconName bits and priority")
{
    // Priority: active > valid > directions
    CHECK(Lanes::iconName(2, 8, 32) == "SLIGHT_RIGHT"); // active=32 -> SLIGHT_RIGHT
    CHECK(Lanes::iconName(2, 8, 0) == "TURN_LEFT");     // valid=8 -> TURN_LEFT
    CHECK(Lanes::iconName(2, 0, 0) == "STRAIGHT");      // directions=2 -> STRAIGHT
    CHECK(Lanes::iconName(0, 0, 0) == "STRAIGHT");      // 0 -> STRAIGHT

    // Individual bits
    CHECK(Lanes::iconName(2, 0, 0) == "STRAIGHT");
    CHECK(Lanes::iconName(16, 0, 0) == "SLIGHT_LEFT");
    CHECK(Lanes::iconName(32, 0, 0) == "SLIGHT_RIGHT");
    CHECK(Lanes::iconName(8, 0, 0) == "TURN_LEFT");
    CHECK(Lanes::iconName(64, 0, 0) == "TURN_RIGHT");
    CHECK(Lanes::iconName(4, 0, 0) == "SHARP_LEFT");
    CHECK(Lanes::iconName(128, 0, 0) == "SHARP_RIGHT");
    CHECK(Lanes::iconName(256, 0, 0) == "UTURN");
    CHECK(Lanes::iconName(512, 0, 0) == "STRAIGHT"); // unknown bit -> STRAIGHT
}
