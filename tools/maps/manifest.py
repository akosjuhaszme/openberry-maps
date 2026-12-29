#!/usr/bin/env python3
"""maps.json for the app: manifest.py 20261229 out-directory"""
import hashlib, json, os, sys

BASE = 'https://github.com/akosjuhaszme/openberry-maps/releases/download/map-data/'
day, folder = sys.argv[1:3]


def entry(name, **more):
    path = os.path.join(folder, name)
    sha = hashlib.sha256()
    with open(path, 'rb') as f:
        for block in iter(lambda: f.read(1 << 20), b''): sha.update(block)
    return dict(file=name, url=BASE + name, size=os.path.getsize(path), sha256=sha.hexdigest(), **more)


json.dump({'format': 1, 'date': day,
           'maps': [entry('hungary.pmtiles', id='hungary', name='Hungary')],
           'cameras': [entry('cameras-hu.csv', id='hu')]}, sys.stdout, indent=1)
