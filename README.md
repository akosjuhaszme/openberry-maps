# BerryMaps

Native maps app for BlackBerry 10 (tested on a Q5): configurable OpenStreetMap/CARTO
base maps, GPS position, Google Places search, Google Routes directions and
turn-by-turn guidance (car, walk, bike, public transport). Design notes, measurements
and decisions (in Italian): [PROGETTO.md](PROGETTO.md).

## Layout

- `app/` – BerryMaps (Cascades, Qt 4.8). `powershell -File app\package.ps1 -Install`
  builds, packages and installs it on the phone over SSH (root).
- `probe/` – BerryProbe, the "Fase 0" hardware diagnostic app.
- `tools/installbar.sh` – unsigned .bar installer run on the phone as root.

## Build requirements

- BlackBerry 10 NDK 10.3.1 in `C:\bbndk` (the packager needs its bundled JRE 1.7).
- mbedTLS 2.28.9 (TLS 1.2), vendored in `third_party/mbedtls`; no sibling
  checkout is required.

## Keys (never in the repository)

One-line files on the phone, read at startup:

- `/accounts/1000/shared/misc/berrymaps_apikey.txt` – Google Maps Platform key
  (Places API (New), Geocoding, Routes)

Base maps default to keyless OpenStreetMap Standard. CARTO Voyager, CARTO Dark Matter,
and a custom HTTPS tile URL template can be selected in map settings.

Log: `/accounts/1000/shared/misc/berrymaps.log`.
