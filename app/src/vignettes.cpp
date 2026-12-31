#include "vignettes.hpp"

#include <math.h>
#include <stdlib.h>

namespace {

const double kMetresPerLat = 111200.0;
const double kMetresPerLon = 75300.0;       // at 47.4 degrees north, good enough for all of Hungary
const double kNearM = 80.0;                 // the two carriageways, simplified to 30 m
const double kSampleM = 200.0;
const double kIgnoreM = 1000.0;             // the end of a vignette is known to about this much
const double kFirstExitM = 10000.0;         // already on it: leave a way to the next exit
const double kMinSpacingM = 3000.0;         // about the distance between two exits

double metresBetween(const Vignettes::Point &a, const Vignettes::Point &b)
{
    const double x = (a.lon - b.lon) * kMetresPerLon, y = (a.lat - b.lat) * kMetresPerLat;
    return sqrt(x * x + y * y);
}

double metresToSegment(const Vignettes::Point &p, const Vignettes::Point &a, const Vignettes::Point &b)
{
    const double ax = (a.lon - p.lon) * kMetresPerLon, ay = (a.lat - p.lat) * kMetresPerLat;
    const double dx = (b.lon - a.lon) * kMetresPerLon, dy = (b.lat - a.lat) * kMetresPerLat;
    const double length2 = dx * dx + dy * dy;
    double t = length2 > 0 ? -(ax * dx + ay * dy) / length2 : 0;
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    const double x = ax + t * dx, y = ay + t * dy;
    return sqrt(x * x + y * y);
}

void close(Vignettes::Stretch *current, std::vector<Vignettes::Stretch> *out)
{
    // A driver already on the motorway cannot avoid the way to the next exit.
    if (current->metres > (current->fromStart ? kFirstExitM + kIgnoreM : kIgnoreM)) out->push_back(*current);
    current->points.clear();
    current->metres = 0;
    current->fromStart = false;
}

} // namespace

int Vignettes::load(const std::string &csv)
{
    m_sections.clear();
    size_t at = 0;
    while (at < csv.size()) {
        size_t end = csv.find('\n', at);
        if (end == std::string::npos) end = csv.size();
        const std::string line = csv.substr(at, end - at);
        at = end + 1;
        const size_t semicolon = line.find(';');
        if (line.empty() || line[0] == '#' || semicolon == std::string::npos) continue;

        Section s;
        s.always = line[0] == '!';
        size_t from = s.always ? 1 : 0;
        while (from <= semicolon) {
            size_t comma = line.find(',', from);
            if (comma == std::string::npos || comma > semicolon) comma = semicolon;
            s.counties.push_back(line.substr(from, comma - from));
            from = comma + 1;
        }
        const char *c = line.c_str() + semicolon + 1;
        for (;;) {
            char *next = 0;
            Point p;
            p.lat = strtod(c, &next);
            if (next == c) break;
            c = next;
            p.lon = strtod(c, &next);
            if (next == c) break;
            c = next;
            if (s.line.empty()) {
                s.minLat = s.maxLat = p.lat;
                s.minLon = s.maxLon = p.lon;
            }
            if (p.lat < s.minLat) s.minLat = p.lat;
            if (p.lat > s.maxLat) s.maxLat = p.lat;
            if (p.lon < s.minLon) s.minLon = p.lon;
            if (p.lon > s.maxLon) s.maxLon = p.lon;
            s.line.push_back(p);
        }
        if (s.line.size() > 1) m_sections.push_back(s);
    }
    return int(m_sections.size());
}

const Vignettes::Section *Vignettes::sectionAt(const Point &p, bool toll) const
{
    const double dLat = kNearM / kMetresPerLat, dLon = kNearM / kMetresPerLon;
    const Section *best = 0;
    double bestM = kNearM;
    for (size_t i = 0; i < m_sections.size(); ++i) {
        const Section &s = m_sections[i];
        if (!toll && !s.always) continue;
        if (p.lat < s.minLat - dLat || p.lat > s.maxLat + dLat || p.lon < s.minLon - dLon || p.lon > s.maxLon + dLon) continue;
        for (size_t j = 1; j < s.line.size(); ++j) {
            const double m = metresToSegment(p, s.line[j - 1], s.line[j]);
            if (m < bestM) { bestM = m; best = &s; }
        }
    }
    return best;
}

std::vector<Vignettes::Stretch> Vignettes::uncovered(const double *lats, const double *lons, const char *toll, int n,
                                                     const std::set<std::string> &owned) const
{
    std::vector<Stretch> out;
    Stretch current;
    current.metres = 0;
    current.fromStart = false;
    double travelled = 0;
    for (int i = 1; i < n; ++i) {
        Point a, b;
        a.lat = lats[i - 1]; a.lon = lons[i - 1];
        b.lat = lats[i]; b.lon = lons[i];
        const double metres = metresBetween(a, b);
        const bool onToll = toll[i] && toll[i - 1];
        const int parts = 1 + int(metres / kSampleM);
        for (int j = 1; j <= parts; ++j) {
            Point p;
            p.lat = a.lat + (b.lat - a.lat) * j / parts;
            p.lon = a.lon + (b.lon - a.lon) * j / parts;
            const Section *s = sectionAt(p, onToll);
            bool covered = true;
            if (s) {
                covered = false;
                for (size_t k = 0; k < s->counties.size() && !covered; ++k) covered = owned.count(s->counties[k]) > 0;
            }
            if (covered) {
                close(&current, &out);
            } else {
                if (current.points.empty()) current.fromStart = travelled < 500;
                else current.metres += metres / parts;
                current.points.push_back(p);
            }
            travelled += metres / parts;
        }
    }
    close(&current, &out);
    return out;
}

bool Vignettes::block(const std::vector<Stretch> &stretches, std::vector<Point> *blocks)
{
    double total = 0;
    for (size_t i = 0; i < stretches.size(); ++i) total += stretches[i].metres;
    const size_t before = blocks->size();
    const int room = int(kMaxBlocks) - int(before);
    if (room <= 0 || total <= 0) return false;
    double spacing = total / (room > 1 ? room / 2 : 1);
    if (spacing < kMinSpacingM) spacing = kMinSpacingM;
    for (size_t i = 0; i < stretches.size(); ++i) {
        const Stretch &s = stretches[i];
        double metres = 0;
        double next = s.fromStart ? kFirstExitM : (s.metres / 2 < 600 ? s.metres / 2 : 600);
        for (size_t j = 1; j < s.points.size(); ++j) {
            metres += metresBetween(s.points[j - 1], s.points[j]);
            if (metres < next) continue;
            if (blocks->size() >= size_t(kMaxBlocks)) return true;
            blocks->push_back(s.points[j]);
            next += spacing;
        }
    }
    return blocks->size() > before;
}
