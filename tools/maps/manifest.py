#!/usr/bin/env python3
"""maps.json for the app: manifest.py parts-directory previous-maps.json > maps.json

parts-directory holds one json per region built now (see entry.py). A region whose
build failed keeps its previous entry, its file is still on the release.
"""
import glob, json, os, sys

parts, previous = sys.argv[1:3]
wanted = [r['id'] for r in json.load(open(os.path.join(os.path.dirname(__file__), 'regions.json')))]
maps = {}
if os.path.exists(previous):
    maps = {m['id']: m for m in json.load(open(previous)).get('maps', []) if 'names' in m}
for path in glob.glob(os.path.join(parts, '**', '*.json'), recursive=True):
    entry = json.load(open(path))
    maps[entry['id']] = entry
json.dump({'format': 1, 'maps': [maps[i] for i in wanted if i in maps]}, sys.stdout, indent=1, ensure_ascii=False)
