#!/usr/bin/env python3
"""Writes app/assets/vignettes/hu.csv: which county e-vignette covers which stretch of motorway.

The counties and their km sections are Annex 1 of decree 45/2020. (XI. 28.) ITM
(https://njt.jog.gov.hu/jogszabaly/2020-45-20-7Q.26, the version in force from 2027-01-01). It changes
about once a year; a coming version is at the same address with the next number at the end: update COUNTIES and run this again. The geometry comes from the public Valhalla server
(OpenStreetMap data, ODbL); the kilometres are counted along it from the decree's first section
and match the decree's last one to about 1 km (printed at the end of each line).

Usage: python3 tools/vignettes/make_hu.py > app/assets/vignettes/hu.csv
"""
import json
import math
import sys
import time
import urllib.request

SERVER = "https://valhalla1.openstreetmap.de/route"

# motorway: (points to route through, street name, shortest manoeuvre kept, km at the start, last km)
ROADS = {
    "M0": ([(47.445, 18.86), (47.43, 18.95), (47.40, 19.25), (47.50, 19.30), (47.60, 19.13), (47.63, 19.07)], ("M0",), 7, 0, 999),
    "M1": ([(47.462, 18.965), (47.928, 17.097)], ("M1",), 2, 10.0, 172.6),
    "M2": ([(47.598, 19.129), (47.815, 19.093)], ("M2",), 2, 17.3, 999),
    "M3": ([(47.545, 19.135), (47.88, 20.83), (48.09, 22.28)], ("M3",), 2, 10.2, 999),
    "M4": ([(47.425, 19.264), (47.2607, 20.8491)], ("M4", "E 60"), 20, 20.5, 153.2),
    "M4 (Berettyóújfalu)": ([(47.52, 21.55), (47.05, 21.95)], ("E 79",), 20, 208, 242.3),
    "M5": ([(47.44, 19.13), (46.10, 19.90)], ("M5",), 2, 12.4, 999),
    "M6": ([(47.399, 18.984), (45.77, 18.61)], ("E 73",), 2, 14.1, 210.7),
    "M7": ([(47.462, 18.965), (46.41, 16.55)], ("M7",), 2, 10.0, 234.5),
    "M15": ([(47.80, 17.40), (48.05, 17.13)], ("M15",), 2, 0.7, 999),
    "M19": ([(47.66, 17.90), (47.69, 17.66)], ("M19",), 2, 0, 999),
    "M25": ([(47.72, 20.32), (47.87, 20.392)], ("M25",), 2, 0, 999),
    "M30": ([(47.85, 20.76), (48.60, 21.25)], ("M30", "E 71"), 20, 0, 88.8),
    "M31": ([(47.485, 19.31), (47.60, 19.38)], ("M31",), 2, 0, 999),
    "M35": ([(47.88, 21.0), (47.35, 21.60)], ("M35",), 2, 0.5, 999),
    "M43": ([(46.32, 20.05), (46.21, 20.791)], ("E 68",), 2, 0.8, 57.9),
    "M44": ([(47.05, 19.62), (46.711, 21.009)], ("M44",), 2, 0.4, 999),
    "M49": ([(47.93, 22.10), (47.885, 22.565)], ("M49",), 2, 0, 999),
    "M60": ([(46.10, 18.63), (46.06, 18.14)], ("M60",), 2, -0.5, 999),
    "M70": ([(46.40, 16.80), (46.52, 16.50)], ("E 653",), 10, 0, 999),
    "M76": ([(46.55, 17.20), (46.72, 17.24)], ("M76",), 2, 0, 999),
    "M85": ([(47.676, 17.548), (47.72, 16.50)], ("M85",), 2, 0, 999),
    "M86": ([(47.24, 16.62), (47.65, 17.25)], ("M86",), 2, 80.5, 999),
}
# M51 (3 km between the M0 and the M5, Pest) is left out: too short to matter.

# county, motorway, first and last km of its vignette (-9 / 999: the whole road). They overlap on purpose.
COUNTIES = """\
Bács-Kiskun;M5;52.68;139.3
Bács-Kiskun;M44;0;43.95
Baranya;M6;162.07;999
Baranya;M60;-9;999
Békés;M44;57.42;999
Borsod-Abaúj-Zemplén;M3;113.35;174.85
Borsod-Abaúj-Zemplén;M30;-9;999
Csongrád-Csanád;M5;113.5;999
Csongrád-Csanád;M43;-9;999
Fejér;M1;26.11;56
Fejér;M6;24.29;97.23
Fejér;M7;23;90
Győr-Moson-Sopron;M1;93.93;999
Győr-Moson-Sopron;M15;-9;999
Győr-Moson-Sopron;M19;-9;999
Győr-Moson-Sopron;M85;-9;999
Győr-Moson-Sopron;M86;115.55;999
Hajdú-Bihar;M3;164.25;220.94
Hajdú-Bihar;M4 (Berettyóújfalu);-9;999
Hajdú-Bihar;M35;-9;999
Heves;M25;-9;999
Heves;M3;38.95;127.75
Jász-Nagykun-Szolnok;M4;93.52;999
Jász-Nagykun-Szolnok;M44;38.08;79.32
Komárom-Esztergom;M1;47.98;111.37
Komárom-Esztergom;M19;-9;5.38
Pest;M0;-9;999
Pest;M1;-9;38.63
Pest;M2;-9;999
Pest;M3;-9;54.54
Pest;M31;-9;999
Pest;M4;-9;98.38
Pest;M44;-9;32.73
Pest;M5;-9;67.26
Pest;M6;-9;33.64
Pest;M7;-9;30
Somogy;M7;90;190.2
Somogy;M76;-9;999
Szabolcs-Szatmár-Bereg;M3;203;999
Szabolcs-Szatmár-Bereg;M49;-9;999
Tolna;M6;74.75;172.49
Vas;M86;-9;123.58
Veszprém;M7;80;97.5
Zala;M7;182.81;999
Zala;M70;-9;999
Zala;M76;4.45;999"""
RULES = [(c, m, float(a), float(b)) for c, m, a, b in (l.split(";") for l in COUNTIES.splitlines())]
TOLERANCE_KM = 0.03
# Toll roads OpenStreetMap doesn't know as such yet: "!" makes the app go by the geometry alone.
NOT_TOLL_IN_OSM = ("M49",)


def xy(p):
    return p[1] * 74.8, p[0] * 111.2


def km_between(a, b):
    (ax, ay), (bx, by) = xy(a), xy(b)
    return math.hypot(ax - bx, ay - by)


def decode(text):
    points, value, i = [], [0, 0], 0
    while i < len(text):
        for k in (0, 1):
            result = shift = 0
            while True:
                b = ord(text[i]) - 63
                i += 1
                result |= (b & 31) << shift
                shift += 5
                if b < 32:
                    break
            value[k] += ~(result >> 1) if result & 1 else result >> 1
        points.append((value[0] / 1e6, value[1] / 1e6))
    return points


def route(points):
    last = len(points) - 1
    body = {"costing": "auto", "locations": [
        {"lat": y, "lon": x, "type": "break" if i in (0, last) else "through"} for i, (y, x) in enumerate(points)]}
    request = urllib.request.Request(SERVER, json.dumps(body).encode(), {
        "Content-Type": "application/json",
        "User-Agent": "OpenBerryMaps-tools (+https://github.com/akosjuhaszme/openberry-maps)"})
    return json.load(urllib.request.urlopen(request, timeout=60))["trip"]["legs"]


def simplify(points):
    if len(points) < 3:
        return points
    (ax, ay), (bx, by) = xy(points[0]), xy(points[-1])
    length2 = (bx - ax) ** 2 + (by - ay) ** 2 or 1e-12
    worst, at = 0, 0
    for i in range(1, len(points) - 1):
        px, py = xy(points[i])
        t = max(0, min(1, ((px - ax) * (bx - ax) + (py - ay) * (by - ay)) / length2))
        d = math.hypot(px - ax - t * (bx - ax), py - ay - t * (by - ay))
        if d > worst:
            worst, at = d, i
    if worst <= TOLERANCE_KM:
        return [points[0], points[-1]]
    return simplify(points[:at + 1])[:-1] + simplify(points[at:])


def main():
    sys.setrecursionlimit(10000)
    print("# Motorway stretches of Hungary and the county e-vignettes valid there. Made by tools/vignettes/make_hu.py")
    print("# Decree 45/2020. (XI. 28.) ITM, Annex 1, as in force from 2027-01-01; geometry (c) OpenStreetMap contributors, ODbL")
    for road, (through, names, shortest, km, last_km) in ROADS.items():
        for leg in route(through):
            shape = decode(leg["shape"])
            for m in leg["maneuvers"]:
                if m["length"] < shortest or not set(names) & set(m.get("street_names", [])):
                    continue
                points = shape[m["begin_shape_index"]:m["end_shape_index"] + 1]
                current, stretch = None, []

                def flush():
                    if current and len(stretch) > 1:
                        print(("!" if road in NOT_TOLL_IN_OSM else "") + ",".join(current) + ";" + " ".join("%.5f %.5f" % p for p in simplify(stretch)))

                for i, p in enumerate(points):
                    q = points[i - 1] if i else p
                    parts = max(1, int(km_between(p, q) / 0.2))
                    for j in range(1, parts + 1):
                        v = (q[0] + (p[0] - q[0]) * j / parts, q[1] + (p[1] - q[1]) * j / parts)
                        km += km_between(p, q) / parts
                        counties = sorted(c for c, r, a, b in RULES if r == road and a <= km < min(b, last_km))
                        if counties != current:
                            if stretch:
                                stretch.append(v)
                            flush()
                            current, stretch = counties, []
                        stretch.append(v)
                flush()
        print(road, "ends at km %.1f" % km, file=sys.stderr)
        time.sleep(0.5)


if __name__ == "__main__":
    main()
