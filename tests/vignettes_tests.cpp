#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "vignettes.hpp"

#include <fstream>
#include <sstream>

namespace {

// A motorway due east along 47 N: 20 km Pest, 10 km both, 40 km Heves (0.0133 degrees = 1 km).
const char kRoad[] =
    "# comment\n"
    "Pest;47.0 19.0 47.0 19.2656\n"
    "Heves,Pest;47.0 19.2656 47.0 19.3984\n"
    "Heves;47.0 19.3984 47.0 19.9296\n";

struct Route
{
    std::vector<double> lats, lons;
    std::vector<char> toll;
    Route(double lat, double fromLon, double toLon, char isToll)
    {
        for (int i = 0; i <= 10; ++i) {
            lats.push_back(lat);
            lons.push_back(fromLon + (toLon - fromLon) * i / 10);
            toll.push_back(isToll);
        }
    }
};

std::vector<Vignettes::Stretch> check(const Vignettes &v, const Route &r, const char *county)
{
    std::set<std::string> owned;
    if (*county) owned.insert(county);
    return v.uncovered(&r.lats[0], &r.lons[0], &r.toll[0], int(r.lats.size()), owned);
}

} // namespace

TEST_CASE("a vignette covers its county and the shared stretch")
{
    Vignettes v;
    REQUIRE(v.load(kRoad) == 3);
    const Route r(47.0002, 18.9, 19.95, 1);
    std::vector<Vignettes::Stretch> s = check(v, r, "Pest");
    REQUIRE(s.size() == 1);
    CHECK(s[0].metres == doctest::Approx(40000).epsilon(0.02));
    CHECK_FALSE(s[0].fromStart);
    CHECK(s[0].points[0].lon == doctest::Approx(19.3984).epsilon(0.001));
    s = check(v, r, "Heves");
    REQUIRE(s.size() == 1);
    CHECK(s[0].metres == doctest::Approx(20000).epsilon(0.03));
    CHECK(check(v, r, "Vas").at(0).metres == doctest::Approx(70000).epsilon(0.02));
}

TEST_CASE("roads that need no vignette do not count")
{
    Vignettes v;
    v.load(kRoad);
    CHECK(check(v, Route(47.0002, 18.9, 19.95, 0), "").empty());    // beside the motorway, no toll
    CHECK(check(v, Route(47.01, 18.9, 19.95, 1), "").empty());      // another toll road, 1 km away
    CHECK(check(v, Route(47.0, 19.39, 19.405, 1), "Pest").empty()); // ends 500 m past the border
}

TEST_CASE("blocks: the first soon after the border, room left for another round")
{
    Vignettes v;
    v.load(kRoad);
    std::vector<Vignettes::Point> blocks;
    REQUIRE(Vignettes::block(check(v, Route(47.0, 18.9, 19.95, 1), "Pest"), &blocks));
    CHECK(blocks.size() >= 10);
    CHECK(blocks.size() <= 25);
    CHECK((blocks[0].lon - 19.3984) * 75.3 < 1.0);
    while (Vignettes::block(check(v, Route(47.0, 18.9, 19.95, 1), ""), &blocks)) {}
    CHECK(blocks.size() == size_t(Vignettes::kMaxBlocks));
}

TEST_CASE("already on the motorway: the next exit stays open")
{
    Vignettes v;
    v.load(kRoad);
    CHECK(check(v, Route(47.0, 19.5, 19.6, 1), "Pest").empty());    // 7.5 km to the exit
    std::vector<Vignettes::Stretch> s = check(v, Route(47.0, 19.5, 19.92, 1), "Pest");
    REQUIRE(s.size() == 1);
    CHECK(s[0].fromStart);
    std::vector<Vignettes::Point> blocks;
    REQUIRE(Vignettes::block(s, &blocks));
    CHECK((blocks[0].lon - 19.5) * 75.3 > 9.5);
}

TEST_CASE("the bundled list")
{
    std::ifstream file(OBM_SOURCE_DIR "/app/assets/vignettes/hu.csv");
    std::stringstream text;
    text << file.rdbuf();
    Vignettes v;
    CHECK(v.load(text.str()) > 60);
    // Along the M3 near Gyöngyös: Heves, not Pest.
    double lats[2], lons[2];
    char toll[2] = { 1, 1 };
    bool found = false;
    std::string line;
    std::istringstream lines(text.str());
    while (std::getline(lines, line)) {
        if (line.compare(0, 6, "Heves;") != 0) continue;
        std::istringstream in(line.substr(6));
        double lat, lon, lat2, lon2;
        in >> lat >> lon;
        while (in >> lat2 >> lon2) {
            const double km = (lon2 - lon) * 75.3;
            if (km > 1.5 || km < -1.5) {
                lats[0] = lat; lons[0] = lon; lats[1] = lat2; lons[1] = lon2;
                found = true;
            }
            lat = lat2; lon = lon2;
        }
    }
    REQUIRE(found);
    std::set<std::string> owned;
    owned.insert("Heves");
    CHECK(v.uncovered(lats, lons, toll, 2, owned).empty());
}

TEST_CASE("\"!\": a new toll road the server does not know as one yet")
{
    Vignettes v;
    REQUIRE(v.load("Pest;47.0 19.0 47.0 19.2656\n!Vas;47.1 19.0 47.1 19.2656\n") == 2);
    CHECK(check(v, Route(47.0, 18.9, 19.95, 0), "").empty());
    REQUIRE(check(v, Route(47.1, 18.9, 19.95, 0), "Pest").size() == 1);
    CHECK(check(v, Route(47.1, 18.9, 19.95, 0), "Vas").empty());
}
