#ifndef VIGNETTES_HPP_
#define VIGNETTES_HPP_

#include <set>
#include <string>
#include <vector>

// Hungarian county e-vignettes: which motorway stretches of a route the driver has none for,
// and where to block them so that the next route leaves the motorway in time
// (C++03, no Qt: tests/vignettes_tests.cpp).
class Vignettes
{
public:
    struct Point { double lat, lon; };
    struct Stretch
    {
        std::vector<Point> points;
        double metres;
        bool fromStart;     // the route begins on it: the driver is already there
    };

    // Most points the public Valhalla server takes as exclude_locations.
    enum { kMaxBlocks = 50 };

    // Lines of "county,county;lat lon lat lon ..." (tools/vignettes/make_hu.py); "!" in
    // front: a toll road even where the server doesn't say so. Returns the number of stretches.
    int load(const std::string &csv);
    bool empty() const { return m_sections.empty(); }

    // Motorway of the route no owned county covers. toll[i]: point i is on a toll road
    // (Valhalla's flag), so that a road running beside the motorway doesn't count.
    std::vector<Stretch> uncovered(const double *lats, const double *lons, const char *toll, int n,
                                   const std::set<std::string> &owned) const;

    // Adds points that block these stretches, up to kMaxBlocks in all, leaving room for
    // another round: the next route may use a different motorway. False = nothing added.
    static bool block(const std::vector<Stretch> &stretches, std::vector<Point> *blocks);

private:
    struct Section
    {
        bool always;        // "!" in the file
        std::vector<std::string> counties;
        std::vector<Point> line;
        double minLat, maxLat, minLon, maxLon;
    };

    const Section *sectionAt(const Point &p, bool toll) const;

    std::vector<Section> m_sections;
};

#endif /* VIGNETTES_HPP_ */
