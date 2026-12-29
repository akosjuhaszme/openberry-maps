#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "speedcameras.hpp"

#include <fstream>
#include <sstream>

namespace {
// A road due north along 19.0 E; 0.001 degrees of latitude = 110.5 m.
const char kList[] = "# Data\n47.010000;19.000000;;50\n47.020000;19.000100;180;90\nbroken\n47.030000;19.002000;;\n";
}

TEST_CASE("the list is read, broken lines are skipped")
{
    SpeedCameras s;
    REQUIRE(s.load(kList) == 3);
    CHECK(s.camera(0).limit == 50);
    CHECK(s.camera(0).heading == -1);
    CHECK(s.camera(1).heading == 180);
    CHECK(s.camera(2).limit == 0);
    CHECK(s.load("") == 0);
}

TEST_CASE("without a route: only straight ahead, and in the watched direction")
{
    SpeedCameras s;
    s.load(kList);
    double m = 0;
    CHECK(s.ahead(47.0060, 19.0, 0, 14, -1, &m) == -1);     // 442 m: too early in town
    CHECK(s.ahead(47.0075, 19.0, 0, 14, -1, &m) == 0);
    CHECK(m == doctest::Approx(277).epsilon(0.02));
    CHECK(s.ahead(47.0060, 19.0, 0, 30, -1, &m) == 0);      // faster: earlier
    CHECK(s.ahead(47.0101, 19.0, 0, 14, -1, &m) == -1);     // passed
    CHECK(s.ahead(47.0075, 19.0, 90, 14, -1, &m) == -1);    // going east
    CHECK(s.ahead(47.0180, 19.0, 0, 14, -1, &m) == -1);     // it watches the other direction
    CHECK(s.ahead(47.0220, 19.0, 180, 14, -1, &m) == 1);
    CHECK(s.ahead(47.0280, 19.0, 0, 14, -1, &m) == -1);     // on a parallel road, 150 m aside
    CHECK(s.ahead(47.0075, 19.0, -1, 14, -1, &m) == -1);    // no heading
}

TEST_CASE("on a route: around a bend, each pass, nothing beside it")
{
    SpeedCameras s;
    s.load(kList);
    // East to 19.0, then north past the first two cameras.
    const double lats[] = { 47.009, 47.009, 47.025 };
    const double lons[] = { 18.995, 19.000, 19.000 };
    const double cum[] = { 0, 380, 2149 };
    s.setRoute(lats, lons, cum, 3);
    double m = 0;
    CHECK(s.ahead(47.009, 18.998, 90, 14, 230, &m) == 0);   // before the turn
    CHECK(m == doctest::Approx(260).epsilon(0.03));
    CHECK(s.ahead(47.010, 19.0, 0, 14, 495, &m) == -1);     // passed; the next watches southbound
    CHECK(s.ahead(47.018, 19.0, 0, 14, 1375, &m) == -1);
    s.setRoute(0, 0, 0, 0);
    CHECK(s.ahead(47.009, 18.998, 90, 14, 230, &m) == -1);
}

TEST_CASE("the shipped list")
{
    std::ifstream f(OBM_SOURCE_DIR "/app/assets/cameras/hu.csv");
    std::stringstream text;
    text << f.rdbuf();
    SpeedCameras s;
    CHECK(s.load(text.str()) > 300);
    for (int i = 0; i < s.count(); ++i) {
        CHECK(s.camera(i).lat > 45.7);
        CHECK(s.camera(i).lat < 48.7);
    }
}
