#include "gpxwriter.hpp"

#include <climits>
#include <cmath>
#include <cstddef>

// Contributed by Akos (written with M365 Copilot), reviewed and adapted.

namespace {

bool isFinite(double v)
{
    // NaN fails both comparisons; infinities are outside the double range.
    return v == v && v <= 1.7976931348623157e308 && v >= -1.7976931348623157e308;
}

struct Writer {
    char *out;
    int capacity;
    int pos;
    bool failed;

    Writer(char *buffer, int length) : out(buffer), capacity(length), pos(0), failed(false)
    {
        out[0] = '\0';
    }

    void ch(char c)
    {
        if (failed)
            return;
        if (pos >= capacity - 1) {
            failed = true;
            return;
        }
        out[pos++] = c;
        out[pos] = '\0';
    }

    void str(const char *s)
    {
        while (s != NULL && *s != '\0' && !failed)
            ch(*s++);
    }

    void xml(const char *s)
    {
        for (; s != NULL && *s != '\0' && !failed; ++s) {
            switch (*s) {
            case '&': str("&amp;"); break;
            case '<': str("&lt;"); break;
            case '>': str("&gt;"); break;
            case '"': str("&quot;"); break;
            case '\'': str("&apos;"); break;
            default: ch(*s); break;
            }
        }
    }

    // Zero-padded to at least `width` digits.
    void uint(unsigned long long v, int width)
    {
        char digits[32];
        int count = 0;
        do {
            digits[count++] = (char)('0' + (int)(v % 10ULL));
            v /= 10ULL;
        } while (v != 0ULL);
        while (count < width)
            digits[count++] = '0';
        while (count > 0)
            ch(digits[--count]);
    }

    // Fixed-point, round half away from zero, no negative zero.
    void decimal(double v, int decimals)
    {
        if (!isFinite(v)) {
            failed = true;
            return;
        }
        unsigned long long scale = 1ULL;
        for (int i = 0; i < decimals; ++i)
            scale *= 10ULL;
        const bool negative = v < 0.0;
        const double magnitude = negative ? -v : v;
        const double maxScaled = 9223372036854774784.0;
        if (magnitude > maxScaled / (double)scale) {
            failed = true;
            return;
        }
        const double scaled = std::floor(magnitude * (double)scale + 0.5);
        if (scaled >= maxScaled) {
            failed = true;
            return;
        }
        const unsigned long long rounded = (unsigned long long)scaled;
        if (negative && rounded != 0ULL)
            ch('-');
        uint(rounded / scale, 1);
        if (decimals > 0) {
            ch('.');
            uint(rounded % scale, decimals);
        }
    }
};

long long floorDiv(long long a, long long b)
{
    long long q = a / b;
    if (a % b < 0)
        --q;
    return q;
}

// Days since 1970-01-01 -> proleptic Gregorian date (H. Hinnant's algorithm).
bool civilFromDays(long long days, int *year, int *month, int *day)
{
    if (days > LLONG_MAX - 719468LL)
        return false;
    const long long z = days + 719468LL;
    const long long era = floorDiv(z, 146097LL);
    const long long doe = z - era * 146097LL;
    const long long yoe = (doe - doe / 1460LL + doe / 36524LL - doe / 146096LL) / 365LL;
    long long y = yoe + era * 400LL;
    const long long doy = doe - (365LL * yoe + yoe / 4LL - yoe / 100LL);
    const long long mp = (5LL * doy + 2LL) / 153LL;
    const long long d = doy - (153LL * mp + 2LL) / 5LL + 1LL;
    const long long m = mp + (mp < 10LL ? 3LL : -9LL);
    if (m <= 2LL)
        ++y;
    if (y < 0LL || y > 9999LL)
        return false;
    *year = (int)y;
    *month = (int)m;
    *day = (int)d;
    return true;
}

void isoUtc(Writer &w, long long t)
{
    const long long days = floorDiv(t, 86400LL);
    const long long sod = t - days * 86400LL;
    int year, month, day;
    if (!civilFromDays(days, &year, &month, &day)) {
        w.failed = true;
        return;
    }
    w.uint((unsigned long long)year, 4);
    w.ch('-');
    w.uint((unsigned long long)month, 2);
    w.ch('-');
    w.uint((unsigned long long)day, 2);
    w.ch('T');
    w.uint((unsigned long long)(sod / 3600LL), 2);
    w.ch(':');
    w.uint((unsigned long long)((sod % 3600LL) / 60LL), 2);
    w.ch(':');
    w.uint((unsigned long long)(sod % 60LL), 2);
    w.ch('Z');
}

} // namespace

namespace Gpx {

int writeGpxTrack(const double *lats, const double *lons,
                  const double *elevs, const long long *unixTimes,
                  int n, const char *name, char *out, int outLen)
{
    if (out == NULL || outLen <= 0)
        return -1;
    out[0] = '\0';
    if (n < 0 || lats == NULL || lons == NULL)
        return -1;

    Writer w(out, outLen);
    w.str("<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
          "<gpx version=\"1.1\" creator=\"OpenBerry Maps\" "
          "xmlns=\"http://www.topografix.com/GPX/1/1\"><trk><name>");
    w.xml(name);
    w.str("</name><trkseg>");

    for (int i = 0; i < n && !w.failed; ++i) {
        const double lat = lats[i];
        const double lon = lons[i];
        if (!isFinite(lat) || !isFinite(lon) || lat < -90.0 || lat > 90.0
            || lon < -180.0 || lon > 180.0) {
            w.failed = true;
            break;
        }
        w.str("<trkpt lat=\"");
        w.decimal(lat, 6);
        w.str("\" lon=\"");
        w.decimal(lon, 6);
        w.str("\">");
        if (elevs != NULL) {
            w.str("<ele>");
            w.decimal(elevs[i], 1);
            w.str("</ele>");
        }
        if (unixTimes != NULL) {
            w.str("<time>");
            isoUtc(w, unixTimes[i]);
            w.str("</time>");
        }
        w.str("</trkpt>");
    }
    w.str("</trkseg></trk></gpx>");

    if (w.failed) {
        out[0] = '\0';
        return -1;
    }
    return w.pos;
}

} // namespace Gpx
