#include "maplinks.hpp"

namespace {

// Decimal number at *pos, always with a point, whatever the phone's language. Moves *pos behind it.
bool number(const std::string &s, std::string::size_type *pos, double *value)
{
    std::string::size_type i = *pos;
    const bool negative = i < s.size() && s[i] == '-';
    if (negative) ++i;
    double v = 0, scale = 1;
    int digits = 0;
    bool fraction = false;
    for (; i < s.size(); ++i) {
        const char c = s[i];
        if (c == '.' && !fraction) { fraction = true; continue; }
        if (c < '0' || c > '9') break;
        if (++digits > 15) continue;    // beyond a double's precision
        v = v * 10 + (c - '0');
        if (fraction) scale *= 10;
    }
    if (digits == 0) return false;
    *value = (negative ? -v : v) / scale;
    *pos = i;
    return true;
}

bool valid(double lat, double lon)
{
    return lat >= -90 && lat <= 90 && lon >= -180 && lon <= 180 && !(lat == 0 && lon == 0);
}

bool parameter(const std::string &link, const std::string &name, double *value)
{
    for (std::string::size_type at = link.find(name + "="); at != std::string::npos;
         at = link.find(name + "=", at + 1)) {
        if (at == 0 || (link[at - 1] != '?' && link[at - 1] != '&')) continue;
        std::string::size_type pos = at + name.size() + 1;
        return number(link, &pos, value);
    }
    return false;
}

} // namespace

namespace MapLinks
{

bool openStreetMap(const std::string &link, double *lat, double *lon)
{
    if (link.find("openstreetmap.org") == std::string::npos) return false;
    if (parameter(link, "mlat", lat) && parameter(link, "mlon", lon) && valid(*lat, *lon)) return true;
    std::string::size_type pos = link.find("#map=");
    if (pos == std::string::npos) return false;
    pos += 5;
    double zoom = 0;
    if (!number(link, &pos, &zoom) || pos >= link.size() || link[pos] != '/') return false;
    ++pos;
    if (!number(link, &pos, lat) || pos >= link.size() || link[pos] != '/') return false;
    ++pos;
    return number(link, &pos, lon) && valid(*lat, *lon);
}

bool googlePlace(const std::string &link, double *lat, double *lon)
{
    // The last pair is the place; a link can carry others before it (directions).
    std::string::size_type at = link.rfind("!3d");
    if (at == std::string::npos) return false;
    at += 3;
    if (!number(link, &at, lat) || link.compare(at, 3, "!4d") != 0) return false;
    at += 3;
    return number(link, &at, lon) && valid(*lat, *lon);
}

} // namespace MapLinks
