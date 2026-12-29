#!/usr/bin/env python3
"""Fixed speed cameras of a country from OpenStreetMap (Overpass API).

Usage: cameras.py HU out.csv

One line per camera: lat;lon;direction;maxspeed. direction is the heading of the
traffic it watches in degrees, empty when OpenStreetMap doesn't say.
"""
import json, math, sys, time, urllib.parse, urllib.request

QUERY = '''[out:json][timeout:180];
area["ISO3166-1"="%s"][admin_level=2]->.a;
node["highway"="speed_camera"](area.a)->.c;
rel["type"="enforcement"]["enforcement"="maxspeed"](area.a)->.r;
node(r.r)->.rn;
(.c; .r; .rn;);
out body;'''
SERVERS = ['https://overpass-api.de/api/interpreter', 'https://overpass.private.coffee/api/interpreter']


def ask(query):
    err = None
    for attempt in range(6):
        url = SERVERS[attempt % len(SERVERS)]
        try:
            req = urllib.request.Request(url, urllib.parse.urlencode({'data': query}).encode(),
                                         {'User-Agent': 'OpenBerryMaps-mapdata/1.0'})
            return json.load(urllib.request.urlopen(req, timeout=200))
        except Exception as e:
            err = e
            print(url, e, file=sys.stderr)
            time.sleep(20)
    raise err


def bearing(a, b):
    la1, la2 = math.radians(a['lat']), math.radians(b['lat'])
    d = math.radians(b['lon'] - a['lon'])
    return math.degrees(math.atan2(math.sin(d) * math.cos(la2),
                                   math.cos(la1) * math.sin(la2) - math.sin(la1) * math.cos(la2) * math.cos(d))) % 360


def number(s):
    return s if s and s.isdigit() else ''


country, out = sys.argv[1:3]
data = ask(QUERY % country)['elements']
nodes = {e['id']: e for e in data if e['type'] == 'node'}
rows = {}
covered = set()
for r in data:
    if r['type'] != 'relation': continue
    role = {}
    for m in r['members']:
        if m['type'] == 'node' and m['ref'] in nodes: role.setdefault(m['role'], []).append(nodes[m['ref']])
    for dev in role.get('device', []):
        frm, to = role.get('from', []), role.get('to', []) or [dev]
        head = ''
        if frm and (frm[0]['lat'], frm[0]['lon']) != (to[0]['lat'], to[0]['lon']):
            head = '%d' % round(bearing(frm[0], to[0]))
        speed = number(r.get('tags', {}).get('maxspeed')) or number(dev.get('tags', {}).get('maxspeed'))
        rows[(dev['lat'], dev['lon'], head)] = speed
        covered.add(dev['id'])
for n in nodes.values():
    tags = n.get('tags', {})
    if tags.get('highway') != 'speed_camera' or n['id'] in covered: continue
    # The node's "direction" tag is used both for where the camera looks and for the
    # traffic, so it is not trusted: such a camera warns in both directions.
    rows[(n['lat'], n['lon'], '')] = number(tags.get('maxspeed'))
with open(out, 'w') as f:
    f.write('# Data © OpenStreetMap contributors, ODbL\n')
    for (lat, lon, head), speed in sorted(rows.items()):
        f.write('%.6f;%.6f;%s;%s\n' % (lat, lon, head, speed))
print(len(rows), 'cameras,', sum(1 for k in rows if k[2]), 'with a direction,',
      sum(1 for v in rows.values() if v), 'with a limit')
if len(rows) < 20: sys.exit('too few cameras: the answer looks broken')
