#!/usr/bin/env python3
"""Slim a Protomaps basemap extract down to what OpenBerry Maps draws.

Usage: slim.py in.pmtiles out.pmtiles "Pack name"

Keeps the vector tile (MVT) format, drops the layers, features and properties the
app's renderer (app/src/offline/tilerenderer.cpp) never looks at. The translated
names alone are about half of a tile.
"""
import gzip, json, multiprocessing, sys

from pmtiles.reader import MmapSource, Reader, all_tiles
from pmtiles.tile import Compression, TileType, zxy_to_tileid
from pmtiles.writer import Writer

LANDUSE = {'forest', 'wood', 'park', 'grass', 'grassland', 'meadow', 'garden', 'golf_course',
           'cemetery', 'nature_reserve', 'national_park', 'protected_area', 'scrub', 'wetland',
           'residential', 'industrial', 'commercial', 'railway', 'hospital', 'school', 'university',
           'aerodrome', 'runway', 'taxiway', 'pedestrian', 'platform', 'pitch', 'playground',
           'beach', 'sand', 'allotments', 'zoo', 'military', 'recreation_ground', 'village_green'}
POIS = {'station', 'aerodrome', 'hospital', 'pharmacy', 'fuel', 'charging_station', 'parking',
        'police', 'supermarket', 'hotel', 'bus_stop', 'tram_stop', 'subway_entrance', 'peak',
        'attraction', 'museum', 'castle', 'theatre', 'zoo', 'stadium', 'university', 'townhall',
        'post_office', 'mall', 'place_of_worship', 'park', 'restaurant', 'cafe', 'fast_food',
        'bank', 'atm', 'toilets', 'drinking_water', 'viewpoint', 'camp_site', 'marina', 'ferry_terminal'}
NAMED_ONLY = {'park', 'place_of_worship', 'restaurant', 'cafe', 'fast_food', 'hotel', 'supermarket',
              'attraction', 'peak', 'bus_stop', 'tram_stop'}
# layer -> (properties kept, geometry types kept: 1 point, 2 line, 3 polygon)
LAYERS = {
    'earth': ((), (3,)),
    'landuse': (('kind',), (3,)),
    'water': (('kind', 'name'), (1, 2, 3)),
    'buildings': (('addr_housenumber',), (1, 3)),
    'boundaries': (('kind',), (2,)),
    'roads': (('kind', 'kind_detail', 'name', 'ref', 'is_tunnel', 'is_bridge', 'oneway'), (2,)),
    'places': (('kind', 'kind_detail', 'name', 'population_rank', 'capital'), (1,)),
    'pois': (('kind', 'name', 'min_zoom'), (1,)),
}


def varint(b, i):
    r = s = 0
    while True:
        c = b[i]; i += 1
        r |= (c & 127) << s
        if c < 128: return r, i
        s += 7


def enc(v):
    o = bytearray()
    while v > 127:
        o.append(v & 127 | 128); v >>= 7
    o.append(v)
    return bytes(o)


def fields(b):
    i, n = 0, len(b)
    while i < n:
        t, i = varint(b, i)
        w = t & 7
        if w == 0:
            j = i; v, i = varint(b, i)
        elif w == 2:
            l, i = varint(b, i); v = b[i:i + l]; i += l
        elif w == 5:
            v = b[i:i + 4]; i += 4
        elif w == 1:
            v = b[i:i + 8]; i += 8
        else:
            raise ValueError('wire type %d' % w)
        yield t >> 3, w, v


def ld(field, data):
    return enc(field << 3 | 2) + enc(len(data)) + data


def string_value(v):
    for f, w, x in fields(v):
        if f == 1: return x.decode('utf-8', 'replace')
    return None


def slim_layer(raw, z):
    name = None; extent = 4096; keys = []; values = []; feats = []
    for f, w, v in fields(raw):
        if f == 1: name = v.decode()
        elif f == 2: feats.append(v)
        elif f == 3: keys.append(v.decode())
        elif f == 4: values.append(bytes(v))
        elif f == 5: extent = v
    if name not in LAYERS: return b''
    keep, geoms = LAYERS[name]
    out_keys, out_vals = {}, {}
    out = []
    for feat in feats:
        tags = b''; gtype = 0; geom = b''
        for f, w, v in fields(feat):
            if f == 2: tags = v
            elif f == 3: gtype = v
            elif f == 4: geom = v
        if gtype not in geoms: continue
        props = {}
        i = 0
        while i < len(tags):
            k, i = varint(tags, i); x, i = varint(tags, i)
            props[keys[k]] = values[x]
        kind = string_value(props['kind']) if 'kind' in props else None
        if name == 'landuse' and kind not in LANDUSE: continue
        if name == 'pois' and (kind not in POIS or (kind in NAMED_ONLY and 'name' not in props)): continue
        if name == 'water' and gtype == 1 and ("name" not in props or kind in ("fountain", "swimming_pool")): continue
        if name == 'buildings':
            if gtype == 3: props.pop('addr_housenumber', None)
            elif 'addr_housenumber' not in props: continue
        if name == 'boundaries' and kind not in ('country', 'region'): continue
        if name == 'places' and 'name' not in props: continue
        t = b''
        for k in keep:
            if k not in props: continue
            t += enc(out_keys.setdefault(k, len(out_keys))) + enc(out_vals.setdefault(props[k], len(out_vals)))
        out.append(ld(2, (ld(2, t) if t else b'') + enc(3 << 3) + enc(gtype) + ld(4, geom)))
    if not out: return b''
    body = ld(1, name.encode()) + b''.join(out)
    body += b''.join(ld(3, k.encode()) for k in out_keys) + b''.join(ld(4, v) for v in out_vals)
    return ld(3, body + enc(5 << 3) + enc(extent) + enc(15 << 3) + enc(2))


def slim(job):
    (z, x, y), data = job
    raw = gzip.decompress(data)
    out = b''.join(slim_layer(v, z) for f, w, v in fields(raw) if f == 3)
    return zxy_to_tileid(z, x, y), gzip.compress(out, 9, mtime=0)


def main(src, dst, title):
    with open(src, 'rb') as f, open(dst, 'wb') as o:
        get = MmapSource(f)
        reader = Reader(get)
        header, meta = reader.header(), reader.metadata()
        writer = Writer(o)
        with multiprocessing.Pool() as pool:
            # all_tiles walks a clustered archive in tile id order, imap keeps it.
            for tid, data in pool.imap(slim, all_tiles(get), chunksize=64):
                writer.write_tile(tid, data)
        header['tile_type'] = TileType.MVT
        header['tile_compression'] = Compression.GZIP
        writer.finalize(header, {
            'name': title, 'attribution': '© OpenStreetMap contributors',
            'description': 'OpenStreetMap data (ODbL), cut from the Protomaps basemap',
            'osm_time': meta.get('planetiler:osm:osmosisreplicationtime', ''),
            'schema': 'openberrymaps-1'})


if __name__ == '__main__':
    main(*sys.argv[1:4])
