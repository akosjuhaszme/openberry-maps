#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "gpxwriter.hpp"

#include <cstdlib>
#include <cstring>
#include <string>

namespace {
const char *kHead = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
                    "<gpx version=\"1.1\" creator=\"OpenBerry Maps\" "
                    "xmlns=\"http://www.topografix.com/GPX/1/1\"><trk><name>";
bool has(const char *hay, const char *needle) { return std::strstr(hay, needle) != NULL; }
}

TEST_CASE("two points with elevation and time")
{
    const double lats[2] = {47.497912, 47.5};
    const double lons[2] = {19.040235, 19.05};
    const double elevs[2] = {123.4, 125.6};
    const long long times[2] = {1797237000LL, 1797237060LL};
    char out[4096];
    const int r = Gpx::writeGpxTrack(lats, lons, elevs, times, 2, "Budapest", out, sizeof(out));
    const std::string expected = std::string(kHead) +
        "Budapest</name><trkseg>"
        "<trkpt lat=\"47.497912\" lon=\"19.040235\"><ele>123.4</ele>"
        "<time>2026-12-14T08:30:00Z</time></trkpt>"
        "<trkpt lat=\"47.500000\" lon=\"19.050000\"><ele>125.6</ele>"
        "<time>2026-12-14T08:31:00Z</time></trkpt>"
        "</trkseg></trk></gpx>";
    CHECK(r == (int)expected.size());
    CHECK(expected == out);
}

TEST_CASE("optional fields omitted")
{
    const double lat[1] = {47.0}, lon[1] = {19.0};
    char out[2048];
    CHECK(Gpx::writeGpxTrack(lat, lon, NULL, NULL, 1, "S", out, sizeof(out)) > 0);
    CHECK_FALSE(has(out, "<ele>"));
    CHECK_FALSE(has(out, "<time>"));
    CHECK(has(out, "<trkpt lat=\"47.000000\" lon=\"19.000000\"></trkpt>"));
}

TEST_CASE("name is XML-escaped, UTF-8 kept")
{
    const double lat[1] = {0.0}, lon[1] = {0.0};
    char out[2048];
    CHECK(Gpx::writeGpxTrack(lat, lon, NULL, NULL, 1, "A&B <\"x\">' \xC3\xA1rv\xC3\xADz", out, sizeof(out)) > 0);
    CHECK(has(out, "<name>A&amp;B &lt;&quot;x&quot;&gt;&apos; \xC3\xA1rv\xC3\xADz</name>"));
}

TEST_CASE("small buffer and invalid input")
{
    const double lat[1] = {47.0}, lon[1] = {19.0};
    struct { char buffer[16]; char guard; } d;
    std::memset(d.buffer, 0x55, sizeof(d.buffer));
    d.guard = 'X';
    CHECK(Gpx::writeGpxTrack(lat, lon, NULL, NULL, 1, "T", d.buffer, 16) == -1);
    CHECK(d.guard == 'X');
    CHECK(d.buffer[0] == '\0');

    CHECK(Gpx::writeGpxTrack(NULL, lon, NULL, NULL, 1, "T", d.buffer, 16) == -1);
    CHECK(Gpx::writeGpxTrack(lat, lon, NULL, NULL, -1, "T", d.buffer, 16) == -1);
    d.buffer[0] = 'Q';
    CHECK(Gpx::writeGpxTrack(lat, lon, NULL, NULL, 1, "T", d.buffer, 0) == -1);
    CHECK(d.buffer[0] == 'Q');
    CHECK(Gpx::writeGpxTrack(lat, lon, NULL, NULL, 1, "T", NULL, 100) == -1);
}

TEST_CASE("exact buffer size")
{
    const double lat[1] = {0.0}, lon[1] = {0.0};
    char large[2048], exact[2048];
    const int len = Gpx::writeGpxTrack(lat, lon, NULL, NULL, 1, "E", large, sizeof(large));
    REQUIRE(len > 0);
    CHECK(Gpx::writeGpxTrack(lat, lon, NULL, NULL, 1, "E", exact, len + 1) == len);
    CHECK(std::strcmp(exact, large) == 0);
    CHECK(Gpx::writeGpxTrack(lat, lon, NULL, NULL, 1, "E", exact, len) == -1);
    CHECK(exact[0] == '\0');
}

TEST_CASE("unix time conversion")
{
    const double lat[4] = {0, 0, 0, 0}, lon[4] = {0, 0, 0, 0};
    const long long t[4] = {0LL, 951782400LL, -1LL, 4102444799LL};
    char out[4096];
    CHECK(Gpx::writeGpxTrack(lat, lon, NULL, t, 4, "T", out, sizeof(out)) > 0);
    CHECK(has(out, "<time>1970-01-01T00:00:00Z</time>"));
    CHECK(has(out, "<time>2000-02-29T00:00:00Z</time>"));
    CHECK(has(out, "<time>1969-12-31T23:59:59Z</time>"));
    CHECK(has(out, "<time>2099-12-31T23:59:59Z</time>"));
}

TEST_CASE("negative coordinates and rounding")
{
    const double lat[1] = {-33.8688196}, lon[1] = {-151.2092946};
    const double ele[1] = {-0.04};
    char out[2048];
    CHECK(Gpx::writeGpxTrack(lat, lon, ele, NULL, 1, "N", out, sizeof(out)) > 0);
    CHECK(has(out, "<trkpt lat=\"-33.868820\" lon=\"-151.209295\">"));
    CHECK(has(out, "<ele>0.0</ele>")); // no negative zero
}

TEST_CASE("empty track and NULL name")
{
    const double lat[1] = {0.0}, lon[1] = {0.0};
    char out[2048];
    const std::string expected = std::string(kHead) + "</name><trkseg></trkseg></trk></gpx>";
    CHECK(Gpx::writeGpxTrack(lat, lon, NULL, NULL, 0, NULL, out, sizeof(out)) == (int)expected.size());
    CHECK(expected == out);
}

TEST_CASE("out-of-range or non-finite values are rejected")
{
    const double lat[1] = {91.0}, lon[1] = {19.0};
    char out[2048];
    CHECK(Gpx::writeGpxTrack(lat, lon, NULL, NULL, 1, "I", out, sizeof(out)) == -1);
    CHECK(out[0] == '\0');
    const double okLat[1] = {47.0};
    const double nanEle[1] = {std::strtod("nan", NULL)};
    CHECK(Gpx::writeGpxTrack(okLat, lon, nanEle, NULL, 1, "I", out, sizeof(out)) == -1);
}
