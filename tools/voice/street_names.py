#!/usr/bin/env python3
"""Pick the Hungarian street names worth recording.

The list in use is kept in tools/voice/names-hu.txt. Counts the names and numbers of the roads a car, bicycle or walker can turn
into, in an OpenStreetMap extract, bigger roads counting more. Runs in CI
(.github/workflows/street-voice.yml).

Usage: street_names.py hungary-latest.osm.pbf OUT [--limit N]
Needs: pip install osmium
"""
import argparse
import collections
import re

import osmium

WEIGHT = {"motorway": 5, "trunk": 5, "primary": 5, "secondary": 5, "tertiary": 3,
          "residential": 1, "unclassified": 1, "living_street": 1, "pedestrian": 1}
NUMBER = re.compile(r"^([A-Z]{0,3})[ -]?([0-9]+)$")


def first_name(name):
    # Same as StreetName::choose() in the app: the app looks names up by it.
    return " ".join(name.split(";")[0].split(" / ")[0].split())


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pbf")
    ap.add_argument("out")
    ap.add_argument("--limit", type=int, default=5000)
    args = ap.parse_args()

    names, numbers = collections.Counter(), collections.Counter()
    for way in osmium.FileProcessor(args.pbf, osmium.osm.WAY).with_filter(osmium.filter.KeyFilter("highway")):
        weight = WEIGHT.get(way.tags["highway"].replace("_link", ""))
        if not weight:
            continue
        name = first_name(way.tags.get("name", ""))
        if name and not NUMBER.match(name):
            names[name] += weight
        elif not name:
            for ref in way.tags.get("ref", "").split(";"):
                m = NUMBER.match(ref.strip())
                if m and m.group(1) in ("", "M") and len(m.group(2)) <= 3:
                    numbers[m.group(1) + m.group(2)] += weight

    total = sum(names.values())
    print(len(names), "names,", total, "weighted;", len(numbers), "numbers")
    done = 0
    for i, (_, n) in enumerate(names.most_common(), 1):
        done += n
        if i in (250, 500, 1000, 2000, 3000, 4000, 5000, 7500, 10000, 15000, 20000):
            print("%6d names cover %.1f%%" % (i, 100.0 * done / total))
    top = [n for n, _ in names.most_common(args.limit)]
    print("most frequent:", ", ".join(top[:20]))
    print("least frequent taken:", ", ".join(top[-20:]))
    with open(args.out, "w", encoding="utf-8") as f:
        for name in sorted(top) + sorted(numbers):
            f.write(name + "\n")


if __name__ == "__main__":
    main()
