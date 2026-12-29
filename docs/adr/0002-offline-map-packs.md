# ADR-0002: Downloadable map as vector packs drawn on the phone

Status: accepted, 2026-12-29. Extends ADR-0001 ("Offline", "no bulk prefetch").

## Context
Users want to download the map of their country. The public tile servers forbid bulk downloads for offline
use, so ready-made images are not an option, and images of a whole country at street level
would take many gigabytes.

## Decision
- A separate public repository, [osm-country-packs](https://github.com/akosjuhaszme/osm-country-packs),
  cuts one pack per country (with a margin) out of the Protomaps daily build every month, drops what we
  don't draw, and puts the result (a PMTiles v3 file, zoom 0-15, or 0-14 where it would pass the 2 GiB a
  release file may have) on its release with `maps.json`. It is separate so that other apps can use it too.
- The app downloads it in 4 MB range requests (resumable, SHA-256 checked) into
  `shared/documents/OpenBerryMaps/maps`. Any `.pmtiles` pack copied there works too.
- `app/src/offline` draws 512 px tiles from it on a low priority thread with QPainter, in a
  day and a night style, stretched beyond zoom 15. Letters come from stb_truetype, because
  QFont needs a QApplication, which a Cascades app has not.
- It is a map source of its own, and stands in for an online source while the network fails.

## Consequences
- No server, no key, no cost; the map data is at most a month old.
- Search and routing stay online (Photon, Valhalla). Offline routing would be a separate step.
- The user picks a country and downloads only that. Another country = one line in that repository's `regions.json`.
