#!/usr/bin/env python3
"""Manifest entry of one finished pack: entry.py info.json 20261229 hungary.pmtiles out.json"""
import hashlib, json, os, sys

BASE = 'https://github.com/akosjuhaszme/openberry-maps/releases/download/map-data/'
info, day, pack, out = sys.argv[1:5]
sha = hashlib.sha256()
with open(pack, 'rb') as f:
    for block in iter(lambda: f.read(1 << 20), b''): sha.update(block)
name = os.path.basename(pack)
entry = dict(json.load(open(info)), date=day, file=name, url=BASE + name,
             size=os.path.getsize(pack), sha256=sha.hexdigest())
json.dump(entry, open(out, 'w'), ensure_ascii=False)
