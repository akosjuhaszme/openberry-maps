#!/usr/bin/env python3
"""Write the GeoJSON outline of a country plus a margin: region.py HUN 25 out.geojson"""
import json, math, sys, urllib.request

from shapely import affinity
from shapely.geometry import mapping, shape

URL = ('https://raw.githubusercontent.com/nvkelso/natural-earth-vector/v5.1.2/'
       'geojson/ne_10m_admin_0_countries.geojson')
iso, km, out = sys.argv[1], float(sys.argv[2]), sys.argv[3]
data = json.load(urllib.request.urlopen(URL, timeout=120))
geom = next(shape(f['geometry']) for f in data['features'] if f['properties']['ADM0_A3'] == iso)
squeeze = math.cos(math.radians(geom.centroid.y))
flat = affinity.scale(geom, squeeze, 1, origin=(0, 0)).buffer(km / 111.2).simplify(0.01)
geom = affinity.scale(flat, 1 / squeeze, 1, origin=(0, 0))
json.dump({'type': 'Feature', 'properties': {}, 'geometry': mapping(geom)}, open(out, 'w'))
print('bounds', geom.bounds)
