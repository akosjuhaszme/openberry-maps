# OpenBerry Maps

OpenBerry Maps is a native maps and turn-by-turn navigation app for BlackBerry 10.
It provides configurable raster maps, GPS and network positioning, place search,
reverse geocoding, car, bicycle, pedestrian, and public transport routing. No
account or API keys are required.

This is a fork of <a href="https://github.com/damianolampisti00/BerryMaps">BerryMaps</a>
by Damiano Lampisti, licensed under GPL-3.0. See [LICENSE](LICENSE) and
[THIRD_PARTY.md](THIRD_PARTY.md) for the upstream licence and third-party notices.
The upstream Italian design notes are preserved in [PROGETTO.md](PROGETTO.md).

If OpenBerry Maps is useful to you, you can support its development on
[Ko-fi](https://ko-fi.com/akosjuhaszme). The link and a QR code are also on the app's About page.

<p>
  <img src="docs/screenshots/offline-maps.png" width="360" alt="Choosing a country map to download for offline use">
</p>

## Disclaimer

You drive, the app only helps. Road signs, traffic rules, the police and what you see on the road always come first. Set the route before you start, and don't handle the phone while driving.

Maps, routes, positions, speed limits, speed cameras, arrival times and timetables can be wrong, out of date, incomplete or missing. A route may lead over closed, private or unsuitable roads.

Check yourself whether you need a vignette or have to pay a toll, and whether speed camera warnings are allowed where you drive. Fines, tolls and other costs are yours.

Don't rely on the app in an emergency or where a mistake could put anyone in danger. The online services it uses belong to others and can stop at any time.

OpenBerry Maps is free, open source, alpha software, provided as is, without any warranty. You use it at your own risk. As far as the law allows, its developers and contributors are not liable for any damage, loss, injury, fine or cost arising from its use.

The app shows this notice once before first use, and always on its About page.

## Services and attribution

- Map tiles: OpenStreetMap Standard by default; CARTO Voyager, CARTO Dark Matter,
  or a custom HTTPS tile source can be selected. OpenStreetMap data ©
  [OpenStreetMap contributors](https://www.openstreetmap.org/copyright), ODbL;
  CARTO tiles © [CARTO](https://carto.com/attributions). The app displays the
  selected map source's attribution on the map.
- Routing: [Valhalla](https://github.com/valhalla/valhalla); road data ©
  OpenStreetMap contributors.
- Public transport routing: [Transitous](https://transitous.org/), using MOTIS;
  see [Transitous data sources](https://transitous.org/sources/) for timetable
  providers and attribution.
- Place search and autocomplete: [Photon](https://photon.komoot.io/) by Komoot,
  based on OpenStreetMap data.
- Contacts with a postal address appear in search too. They are read on the phone (Contacts
  permission, optional); only the address of the contact you pick is sent to Photon.
- Calendar events of the next 30 days with a location work the same way (Calendar
  permission, optional).
- Reverse geocoding: [Nominatim](https://nominatim.org/), based on OpenStreetMap data.
- Network positioning: [beaconDB](https://beacondb.net/); optional contribution of
  good GPS observations is off by default.

Public services are rate-limited and have no availability guarantees. The app
respects their usage policies; configure alternative service endpoints in settings
where supported.

## Offline map

Country maps (OpenStreetMap data; Hungary and its neighbours so far, Hungary is about 490 MB) can be
downloaded in Settings. They work without internet and step in by themselves where there is no
signal. Search and routing still need a connection. How the maps are made:
`docs/adr/0002-offline-map-packs.md`.

## County vignettes (Hungary)

With "I only have county vignettes" on (Settings, off by default), car routes use only the motorways of the
ticked counties and leave them where the vignette ends. The stretches come from Annex 1 of decree 45/2020.
(XI. 28.) ITM, the geometry from OpenStreetMap (`tools/vignettes/make_hu.py`, to be run again when the decree changes).
The app looks at the route it gets, blocks the uncovered stretches and asks again, four requests at most.

## Speed cameras

While driving, guided or not, the app warns of fixed speed cameras ahead by voice and on the map. The list
covers Hungary only (OpenStreetMap data, may be incomplete): some countries forbid drivers to use such
warnings. It can be turned off in Settings.

## Voice guidance

Spoken turn-by-turn prompts work offline: short Hungarian and English phrases are recorded at
build time with [Piper](https://github.com/OHF-Voice/piper1-gpl) (free voices, see
`THIRD_PARTY.md`) and chained on the phone. To change the wording, edit
`tools/voice/phrases.json`; the `Voice clips` workflow regenerates `app/assets/voice/` on
any branch except `dev`. The 5000 most frequent Hungarian street names
(from OpenStreetMap, about 87 % of the streets) are recorded the same way by the `Street voice`
workflow; [eSpeak NG](https://github.com/espeak-ng/espeak-ng) reads the others, also offline but
less clearly. Street names can be turned off in Settings. A self-hosted TTS server can be used instead in Settings.

## Opening places from other apps

OpenBerry Maps opens `geo:` links and full Google Maps links, and it is in the *Share* menu for
a text that is an address or contains a map link.

Contacts and Calendar open addresses only in BlackBerry Maps, and no other app can take that
over. Copy the address there instead, then open the search in OpenBerry Maps: the copied address
is the first entry. The clipboard is read only when the search opens. The address is sent to
Photon to find it only when you pick it.

## Keyboard shortcuts (Passport)

The app can be used without touching the screen, e.g. in a car mount. Shortcuts do not work while a text field has focus.

| Key | Action |
| --- | --- |
| I / O | Zoom in / out |
| N | Start guidance on the shown route; while guiding, follow my position again |
| E | End guidance |
| R | Recalculate the route from here (or plan the shown route again) |
| V | Voice guidance on / off |
| H | Heading up / north up |
| Space | Show or hide the list of directions |
| 1–5 | Pick a search result |
| Slide a finger over the keys | Move the map |

## Build and install

The GitHub Actions workflow builds an unsigned development `.bar` for every push
and pull request using the XIAZY BlackBerry 10 toolchain. Download the
`openberrymaps-dev-bar` artifact from a workflow run to install that build.

For a local build, use BlackBerry 10 NDK 10.3.1 and the vendored mbedTLS 2.28.9.
On Windows, `powershell -File app\package.ps1` builds and packages the app.

To install on a rooted BlackBerry 10 phone, configure the phone IP and root SSH
key in the local `package.config.ps1` file, then run
`powershell -File app\package.ps1 -Install`. This copies and installs the `.bar`
over SSH as root. To install manually, copy the `.bar` and `tools/installbar.sh`
to the phone's Downloads folder, open a root shell, and run
`cat /accounts/1000/shared/downloads/installbar.sh | sh -s -- <file.bar>`.
The helper uses the phone's QNX package installer; a rooted device is required.

## Repository layout

- `app/` – OpenBerry Maps application (Cascades, Qt 4.8).
- `probe/` – BerryProbe hardware diagnostic app.
- `tools/installbar.sh` – on-device unsigned `.bar` installer.

The app's log is written to
`/accounts/1000/shared/misc/openberrymaps.log`.

## Feedback

Swipe down from the top > *About* > *Bug report / feedback* is a short form that opens the phone's mail composer with your text and the app and phone version filled in. The app's log goes in only if you tick it, with names and links hidden, and nothing is sent until you press Send. You can also use the [form on GitHub](https://github.com/akosjuhaszme/openberry-maps/issues/new/choose).
