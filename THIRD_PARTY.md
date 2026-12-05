# Third-party components and services

BerryMaps is licensed under the GNU General Public License v3.0 (`LICENSE`).

| Component | Where | Used for | License |
|---|---|---|---|
| [mbed TLS](https://github.com/Mbed-TLS/mbedtls) 2.28.9 | `third_party/mbedtls` (headers and prebuilt ARMv7 library copied from [BBport](https://github.com/damianolampisti00/bbport), commit [`13f8b3e`](https://github.com/damianolampisti00/bbport/commit/13f8b3e2d48a25a32a8a698984610e01a8ef0e67)) | TLS 1.2 to map and Google services | Apache-2.0 OR GPL-2.0-or-later (`third_party/mbedtls/LICENSE`) |
| [libopus](https://opus-codec.org/) | `third_party/opus` (prebuilt armv7) | Decoding spoken guidance | BSD-3-Clause (`third_party/opus/COPYING`) |
| BlackBerry 10 Native SDK / Cascades | build toolchain, system libraries on the phone | UI framework and platform APIs | BlackBerry SDK license; linked as system libraries |

Online services:

- Map data © [OpenStreetMap](https://www.openstreetmap.org/copyright) contributors (ODbL), map tiles © [CARTO](https://carto.com/attributions); the app shows this attribution on the map.
- Search and forward geocoding: [Photon](https://photon.komoot.io/) (OpenStreetMap data).
- Reverse geocoding: [Nominatim](https://nominatim.org/) (OpenStreetMap data).
- Routes: Google Maps Platform Routes API, under Google's terms; users provide their own key (see the README).
