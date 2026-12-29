#!/usr/bin/env python3
"""Outline and names of one entry of regions.json.

Usage: region.py hungary out.geojson out.json
Writes the country's outline plus its margin, and {id, country, names} for the manifest.
"""
import json, math, os, sys, urllib.request

from shapely import affinity
from shapely.geometry import mapping, shape

URL = ('https://raw.githubusercontent.com/nvkelso/natural-earth-vector/v5.1.2/'
       'geojson/ne_10m_admin_0_countries.geojson')
rid, geo_out, info_out = sys.argv[1:4]
region = next(r for r in json.load(open(os.path.join(os.path.dirname(__file__), 'regions.json'))) if r['id'] == rid)
data = json.load(urllib.request.urlopen(URL, timeout=120))
country = next(f for f in data['features'] if f['properties']['ADM0_A3'] == region['iso3'])
geom, props = shape(country['geometry']), country['properties']
squeeze = math.cos(math.radians(geom.centroid.y))
flat = affinity.scale(geom, squeeze, 1, origin=(0, 0)).buffer(region['margin_km'] / 111.2).simplify(0.01)
geom = affinity.scale(flat, 1 / squeeze, 1, origin=(0, 0))
json.dump({'type': 'Feature', 'properties': {}, 'geometry': mapping(geom)}, open(geo_out, 'w'))
json.dump({'id': rid, 'country': props['ISO_A2_EH'],
           'names': {lang: props['NAME_' + lang.upper()] for lang in ('en', 'hu', 'it')}},
          open(info_out, 'w'), ensure_ascii=False)
print(open(info_out).read(), geom.bounds)
