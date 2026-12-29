#ifndef VECTORTILE_HPP_
#define VECTORTILE_HPP_

#include <QByteArray>
#include <QPoint>
#include <QRect>
#include <QVector>

// One decoded Mapbox vector tile, reduced to the properties the map style uses
// (the packs are slimmed to the same set by tools/slim.py of osm-country-packs).
struct VectorFeature
{
    enum Geometry { Unknown = 0, Point = 1, Line = 2, Polygon = 3 };

    VectorFeature() : geometry(Unknown), rank(0), minZoom(0), tunnel(false), bridge(false), capital(false) {}

    int geometry;
    QVector<QVector<QPoint> > parts;    // tile units, 0..extent plus a buffer
    QRect bounds;
    QByteArray kind, detail, name, ref; // UTF-8; name holds the house number of an address
    double rank, minZoom;
    bool tunnel, bridge, capital;
};

struct VectorLayer
{
    VectorLayer() : extent(4096) {}
    QByteArray name;
    int extent;
    QVector<VectorFeature> features;
};

struct VectorTile
{
    QVector<VectorLayer> layers;
    const VectorLayer *layer(const char *name) const;
    // Damaged data never crashes: what could be read is kept, false is returned.
    bool parse(const QByteArray &data);
};

#endif /* VECTORTILE_HPP_ */
