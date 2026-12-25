#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "maplinks.hpp"

TEST_CASE("OpenStreetMap links")
{
    double lat = 0, lon = 0;
    // As written by this app's Share.
    REQUIRE(MapLinks::openStreetMap("https://www.openstreetmap.org/?mlat=47.497913&mlon=19.040236#map=17/47.497913/19.040236", &lat, &lon));
    CHECK(lat == doctest::Approx(47.497913));
    CHECK(lon == doctest::Approx(19.040236));
    // The marker wins over the centre of the map.
    REQUIRE(MapLinks::openStreetMap("https://www.openstreetmap.org/?mlat=-33.5&mlon=-70.25#map=9/1.0/2.0", &lat, &lon));
    CHECK(lat == doctest::Approx(-33.5));
    CHECK(lon == doctest::Approx(-70.25));
    REQUIRE(MapLinks::openStreetMap("https://www.openstreetmap.org/node/123#map=16/47.5/19.05&layers=N", &lat, &lon));
    CHECK(lat == doctest::Approx(47.5));
    CHECK(lon == doctest::Approx(19.05));
    CHECK_FALSE(MapLinks::openStreetMap("https://www.openstreetmap.org/node/123", &lat, &lon));
    CHECK_FALSE(MapLinks::openStreetMap("https://www.openstreetmap.org/?mlat=95&mlon=19", &lat, &lon));
    CHECK_FALSE(MapLinks::openStreetMap("https://www.openstreetmap.org/#map=16/47.5", &lat, &lon));
    CHECK_FALSE(MapLinks::openStreetMap("https://example.org/?mlat=47.5&mlon=19", &lat, &lon));
}

TEST_CASE("the place in a Google Maps link, not the middle of the screen")
{
    double lat = 0, lon = 0;
    REQUIRE(MapLinks::googlePlace("https://www.google.com/maps/place/Parlament/@47.5000,19.0300,15z/data=!3m1!4b1!4m6!3m5!1s0x4741:0x1!8m2!3d47.507111!4d19.045675!16zL20", &lat, &lon));
    CHECK(lat == doctest::Approx(47.507111));
    CHECK(lon == doctest::Approx(19.045675));
    CHECK_FALSE(MapLinks::googlePlace("https://www.google.com/maps/@47.5,19.03,15z", &lat, &lon));
    CHECK_FALSE(MapLinks::googlePlace("https://www.google.com/maps/data=!3d47.5", &lat, &lon));
    CHECK_FALSE(MapLinks::googlePlace("https://www.google.com/maps/data=!3d47.5!4d", &lat, &lon));
}
