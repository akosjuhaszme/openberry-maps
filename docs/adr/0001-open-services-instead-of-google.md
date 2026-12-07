# ADR-0001: Open services instead of Google Maps Platform

**Status:** Proposed
**Date:** 2026-12-05
**Deciders:** @akosjuhaszme

## Context

This repository is a fork of [BerryMaps](https://github.com/damianolampisti00/BerryMaps)
(GPL-3.0), a native BlackBerry 10 maps and navigation app (Cascades, Qt 4.8, NDK 10.3.1).
Upstream already solves the hard platform problems: modern TLS (mbedTLS 2.28, because the
BB10 system TLS is too old for today's HTTPS), tile cache, GPS + beaconDB network position,
turn-by-turn guidance and an Active Frame.

Upstream depends on services each user must pay for or cannot get:

| Feature | Upstream | File(s) |
|---|---|---|
| Base map | CARTO basemaps with a CARTO key | `tilestore.cpp`, `tilefetcher.cpp` |
| Search / autocomplete / place details | Google Places API (New) | `placesclient.cpp` |
| Address / reverse geocoding | Google Geocoding API | `placesclient.cpp` |
| Routes, steps, transit | Google Routes API v2 | `routeclient.cpp`, `polyline.hpp` |
| Spoken prompts | Private BerryAssistant TTS server (Piper, Italian) | `voiceguide.cpp` |
| Build | Windows NDK in `C:\bbndk`, PowerShell, sibling `../BBport` checkout for mbedTLS | `app/BerryMaps.pro`, `app/package.ps1` |

Goal of this fork: anyone with a BB10 phone can install the `.bar` and navigate **without
any API key or private server**, with an English UI (plus Hungarian/Italian translations),
built reproducibly in CI.

Constraints: Qt 4.8 / Cascades only; ARMv7, 2–3 GB RAM; public free services have usage
policies (low volume, proper User-Agent, no bulk download); everything must stay GPL-3.0.

## Decision

1. **Routing: Valhalla** via the public FOSSGIS instance (`valhalla1.openstreetmap.de`),
   endpoint configurable. Profiles: car, bicycle, pedestrian. Valhalla returns maneuvers with
   localized instruction text (Hungarian, English, Italian included) and an encoded polyline
   (precision 6), which maps well to the existing `Navigator`.
2. **Search: Photon** (`photon.komoot.io`) for search-as-you-type, **Nominatim** for reverse
   geocoding, both configurable, with a descriptive User-Agent and client-side rate limiting
   (Nominatim: max 1 request/s, no autocomplete).
3. **Base map: configurable raster tile source**, keyless by default (OSM Standard; CARTO
   Voyager / Dark Matter as options), attribution always shown, no bulk prefetch, respect
   `Cache-Control`. Keep the existing cache.
4. **Network position: beaconDB only** (already in upstream); drop the Google Geolocation path.
5. **Public transport: Transitous (MOTIS 2).** Use its public plan API for journey
   itineraries; transit routes show step guidance but do not start turn-by-turn navigation.
6. **Voice: off by default.** Keep the TTS-server code path behind a configurable URL; plan
   bundled pre-recorded phrase clips per language as a follow-up (voice licence to check).
7. **TLS: vendor mbedTLS** (Apache-2.0) into `third_party/mbedtls` from the GPL-3.0 BBport
   project, so the build no longer needs a sibling checkout.
8. **CI: GitHub Actions with the `ghcr.io/xiazy/blackberry10-toolchain` Docker image**,
   producing an unsigned development `.bar` artifact on every push/PR.
9. **i18n:** wrap all UI strings in `qsTr()`, English as source language, `.ts` files for hu/it.

## Options considered

### Routing
| | Valhalla (public) | OSRM demo server | GraphHopper API | Keep Google |
|---|---|---|---|---|
| Key needed | No | No | Yes (free tier) | Yes (paid) |
| Profiles | car/bike/foot | car only (demo) | car/bike/foot | all + transit |
| Turn text | Localized, server-side | Needs client-side text generation | Localized | Localized |
| Licence | MIT, OSM data ODbL | BSD-2 | Apache-2 (engine) | Proprietary terms |

Valhalla wins: no key, multiple profiles, localized instructions out of the box. Downside:
a free community server with no SLA; we keep the URL configurable so a self-hosted instance
can be used.

### Offline (libosmscout LGPL, Navit GPL-2)
Rejected for v1: large porting effort (libosmscout's Qt client targets Qt 5+), storage and
map-data pipeline needed. Revisit as v2 after the online app works.

## Trade-off analysis

We trade Google's data quality (POIs, traffic, transit) for zero cost, no keys and full
openness. OSM coverage in Europe is very good for roads and addresses; POI search is weaker
than Google's. Free services are rate-limited, which is fine for a personal / small community
app but needs a self-host option if usage grows.

## Consequences

- Easier: install and use without any account; reproducible CI builds; contributions.
- Harder: we depend on volunteer-run endpoints; must honour their usage policies.
- Revisit: transit, offline maps, traffic, voice clips, upstreaming generic fixes to BerryMaps.

## Action items

Tracked as GitHub issues (one per numbered decision above).
