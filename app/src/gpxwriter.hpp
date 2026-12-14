#ifndef GPXWRITER_HPP_
#define GPXWRITER_HPP_

// GPX 1.1 track writer (C++03, no Qt, no exceptions, locale-independent).
namespace Gpx {

// Writes a single-segment GPX 1.1 track into `out`.
// elevs and unixTimes may be NULL (then <ele>/<time> are omitted).
// Coordinates: 6 decimals, lat [-90,90], lon [-180,180]; elevation: 1 decimal.
// Times: Unix seconds -> ISO-8601 UTC ("2026-12-14T08:30:00Z"), years 0000..9999.
// name is XML-escaped; NULL gives an empty <name></name>.
// Returns bytes written (without the terminating NUL), or -1 on invalid input
// or if out is too small. Never writes past outLen; if out != NULL and
// outLen > 0, out is NUL-terminated (empty string on failure).
int writeGpxTrack(const double *lats, const double *lons,
                  const double *elevs, const long long *unixTimes,
                  int n, const char *name, char *out, int outLen);

} // namespace Gpx

#endif /* GPXWRITER_HPP_ */
