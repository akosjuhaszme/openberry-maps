// OpenBerry Maps - Valhalla Polyline6 decoder.
// Original version by Akos (written with M365 Copilot).
#include "polyline6.hpp"

#include <cstddef>

namespace {

// Decodes one zigzag value. Returns 1 on success, 0 on bad/incomplete input.
int decodeValue(const char **input, long *result)
{
    const char *p = *input;
    unsigned long value = 0;
    int shift = 0;

    // A 32-bit value needs at most 7 characters.
    for (int i = 0; i < 7; ++i) {
        const unsigned char c = static_cast<unsigned char>(*p);
        if (c < 63 || c > 126)  // also catches the terminating NUL
            return 0;

        const unsigned long chunk = static_cast<unsigned long>(c - 63);
        const unsigned long bits = chunk & 0x1FUL;

        // Overflow guard.
        if (shift >= 32) {
            if (bits != 0)
                return 0;
        } else {
            if (bits > (0xFFFFFFFFUL >> shift))
                return 0;
            value |= bits << shift;
        }
        ++p;

        if ((chunk & 0x20UL) == 0) {
            const unsigned long magnitude = value >> 1;
            if (magnitude > 2147483647UL)
                return 0;
            long decoded = static_cast<long>(magnitude);
            if (value & 1UL)
                decoded = -decoded - 1;
            *result = decoded;
            *input = p;
            return 1;
        }
        shift += 5;
    }
    return 0;
}

bool addOverflows(long acc, long delta)
{
    if (delta > 0 && acc > 2147483647L - delta) return true;
    if (delta < 0 && acc < (-2147483647L - 1L) - delta) return true;
    return false;
}

} // namespace

namespace Polyline6 {

int decode(const char *s, double *lats, double *lons, int maxPts)
{
    if (s == NULL || lats == NULL || lons == NULL || maxPts < 0)
        return kErrBadArgs;

    long lat = 0;
    long lon = 0;
    int count = 0;

    while (*s != '\0') {
        if (count >= maxPts)
            return kErrTooMany;

        long dLat = 0;
        long dLon = 0;
        if (!decodeValue(&s, &dLat) || !decodeValue(&s, &dLon))
            return kErrBadInput;

        if (addOverflows(lat, dLat) || addOverflows(lon, dLon))
            return kErrOverflow;
        lat += dLat;
        lon += dLon;

        const double latitude = static_cast<double>(lat) / 1000000.0;
        const double longitude = static_cast<double>(lon) / 1000000.0;
        if (latitude < -90.0 || latitude > 90.0 || longitude < -180.0 || longitude > 180.0)
            return kErrBadInput;

        lats[count] = latitude;
        lons[count] = longitude;
        ++count;
    }
    return count;
}

} // namespace Polyline6
