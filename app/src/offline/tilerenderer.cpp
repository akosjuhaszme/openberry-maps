#include "tilerenderer.hpp"

#include <QSet>
#include <QVector>
#include <QtAlgorithms>
#include <QtCore/qmath.h>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtGui/QPen>

namespace {

const int kSize = 512;              // geo::kTileSize
const int kCachedTiles = 24;
const int kMaxDetailZoom = 15;      // of the packs; large countries stop at 14

// ------------------------------------------------------------------ style

struct Palette
{
    QRgb land, water, waterText, built, industry, green, forest, field, sand, special, paved;
    QRgb building, buildingEdge, border;
    QRgb motorway, motorwayEdge, trunk, trunkEdge, primary, primaryEdge, secondary, secondaryEdge;
    QRgb minor, minorEdge, path, rail;
    QRgb text, textSoft, halo, shield, shieldText;
};

const Palette kDay = {
    0xfff2efe9, 0xffa8d1e6, 0xff2f6f95, 0xffe9e5de, 0xffe6dfe6, 0xffcdeab4, 0xffb4d8a4, 0xffe3ecca, 0xfff3e8c0, 0xffefe0dc, 0xffe4e0ea,
    0xffd8cec4, 0xffbdb0a4, 0xff9a76a8,
    0xffec8f7a, 0xffc0563f, 0xfff5ad7c, 0xffc97639, 0xfffbd184, 0xffc99a3c, 0xfffaf3a6, 0xffb9ad55,
    0xffffffff, 0xffbfb8ac, 0xffb0785a, 0xff8c8c8c,
    0xff2b2b2b, 0xff55524d, 0xf0ffffff, 0xffffffff, 0xff333333
};

const Palette kNight = {
    0xff242f3e, 0xff15232f, 0xff6fa3c4, 0xff28333f, 0xff2b3444, 0xff263f38, 0xff223a33, 0xff28382f, 0xff38392f, 0xff332f3a, 0xff2d3645,
    0xff303d4e, 0xff3d4b5e, 0xff8a6f9a,
    0xffa8614f, 0xff5e332a, 0xff99693f, 0xff553b26, 0xff857044, 0xff4a4028, 0xff6a6a4a, 0xff3c3e30,
    0xff4a5a70, 0xff1b2430, 0xff7d6a5a, 0xff76808c,
    0xffe2e6ec, 0xffb4bdc9, 0xe01a222d, 0xff3a4759, 0xffe2e6ec
};

enum RoadClass { Motorway, Trunk, Primary, Secondary, Tertiary, Minor, Service, PathRoad, Rail, NoRoad };

RoadClass roadClass(const VectorFeature &f, bool *link)
{
    QByteArray d = f.detail;
    *link = d.endsWith("_link");
    if (*link) d.chop(5);
    if (f.kind == "rail")
        return d == "rail" || d == "light_rail" || d == "tram" || d == "subway" || d == "narrow_gauge" || d == "funicular"
                ? Rail : NoRoad;
    if (d == "motorway") return Motorway;
    if (d == "trunk") return Trunk;
    if (d == "primary") return Primary;
    if (d == "secondary") return Secondary;
    if (d == "tertiary") return Tertiary;
    if (d == "service" || d == "alley" || d == "driveway" || d == "parking_aisle") return Service;
    if (f.kind == "minor_road" || d == "living_street") return Minor;
    if (f.kind == "path") return PathRoad;
    return NoRoad;
}

int roadMinZoom(RoadClass c)
{
    static const int z[] = { 0, 0, 7, 9, 11, 12, 15, 15, 11 };
    return c < NoRoad ? z[c] : 99;
}

// Width in tile pixels: about true to scale at street level, never thinner than readable.
double roadWidth(RoadClass c, bool link, int z)
{
    static const double at17[] = { 30, 28, 26, 24, 22, 18, 10, 5, 4 };
    static const double least[] = { 3.4, 3.2, 2.6, 2.0, 1.8, 1.3, 1.2, 2.0, 1.4 };
    double w = at17[c] * qPow(1.55, z - 17);
    if (link) w *= 0.62;
    return qMax(least[c] * (link ? 0.7 : 1.0), w);
}

void roadColors(const Palette &p, RoadClass c, QRgb *fill, QRgb *edge)
{
    switch (c) {
    case Motorway: *fill = p.motorway; *edge = p.motorwayEdge; break;
    case Trunk: *fill = p.trunk; *edge = p.trunkEdge; break;
    case Primary: *fill = p.primary; *edge = p.primaryEdge; break;
    case Secondary: *fill = p.secondary; *edge = p.secondaryEdge; break;
    default: *fill = p.minor; *edge = p.minorEdge; break;
    }
}

// Areas are drawn in this order, big backgrounds first. -1: not drawn.
int landuseOrder(const QByteArray &k, const Palette &p, int z, QRgb *color)
{
    if (k == "residential") { *color = p.built; return 0; }
    if (k == "industrial" || k == "commercial" || k == "railway" || k == "military") { *color = p.industry; return z >= 9 ? 1 : -1; }
    if (k == "meadow" || k == "grassland" || k == "scrub" || k == "wetland" || k == "allotments") { *color = p.field; return 2; }
    if (k == "hospital" || k == "school" || k == "university") { *color = p.special; return z >= 12 ? 2 : -1; }
    if (k == "forest" || k == "wood") { *color = p.forest; return 3; }
    if (k == "park" || k == "garden" || k == "cemetery" || k == "golf_course" || k == "zoo"
            || k == "recreation_ground" || k == "village_green") { *color = p.green; return 4; }
    if (k == "grass" || k == "pitch" || k == "playground") { *color = p.green; return z >= 13 ? 5 : -1; }
    if (k == "beach" || k == "sand") { *color = p.sand; return 5; }
    if (k == "aerodrome") { *color = p.industry; return 1; }
    if (k == "runway" || k == "taxiway" || k == "pedestrian" || k == "platform") { *color = p.paved; return z >= 12 ? 6 : -1; }
    return -1;   // nature reserves etc. overlap everything else
}

// ------------------------------------------------------------------ geometry

// Where a source tile lands on the tile being drawn.
struct Placement
{
    double scale, dx, dy;
    QPointF map(const QPoint &p) const { return QPointF(p.x() * scale + dx, p.y() * scale + dy); }
    QRectF map(const QRect &r) const
    {
        return QRectF(r.left() * scale + dx, r.top() * scale + dy, r.width() * scale, r.height() * scale);
    }
};

struct Source
{
    QSharedPointer<VectorTile> tile;
    int z, x, y;
    Placement placement(int extent, int tz, int tx, int ty) const
    {
        Placement p;
        const double size = double(kSize) * double(1 << (tz - z));
        p.scale = size / extent;
        p.dx = (double(x) * double(1 << (tz - z)) - tx) * kSize;
        p.dy = (double(y) * double(1 << (tz - z)) - ty) * kSize;
        return p;
    }
};

// Adds a line or ring, leaving out points closer than half a pixel to the last one.
void addPart(QPainterPath *path, const QVector<QPoint> &part, const Placement &pl, bool close)
{
    if (part.size() < 2) return;
    QPointF last = pl.map(part.at(0));
    path->moveTo(last);
    for (int i = 1; i < part.size(); ++i) {
        const QPointF p = pl.map(part.at(i));
        if (i + 1 < part.size() && qAbs(p.x() - last.x()) + qAbs(p.y() - last.y()) < 0.5) continue;
        path->lineTo(p);
        last = p;
    }
    if (close) path->closeSubpath();
}

QPainterPath featurePath(const VectorFeature &f, const Placement &pl)
{
    QPainterPath path;      // odd-even fill: inner rings become holes
    for (int i = 0; i < f.parts.size(); ++i)
        addPart(&path, f.parts.at(i), pl, f.geometry == VectorFeature::Polygon);
    return path;
}

bool onTile(const VectorFeature &f, const Placement &pl, double margin)
{
    const QRectF r = pl.map(f.bounds);
    return r.right() >= -margin && r.bottom() >= -margin && r.left() <= kSize + margin && r.top() <= kSize + margin;
}

struct Drawn
{
    int order;
    const VectorFeature *feature;
    QRgb color;
    bool operator<(const Drawn &o) const { return order < o.order; }
};

struct DrawnRoad
{
    int order;                  // tunnels, ground, bridges; then by importance
    RoadClass cls;
    const VectorFeature *feature;
    double width;
    bool operator<(const DrawnRoad &o) const { return order < o.order; }
};

// ------------------------------------------------------------------ labels

struct Label
{
    enum Kind { Flat, Along, Shield, Poi };
    int kind, priority;
    qint64 worldX, worldY;      // position on the whole map: the same from every tile
    QPointF at;                 // centre (Along: the middle of the text)
    QString text;
    QVector<QPointF> line;      // Along
    double lineAt;              // Along: distance of the middle from the line's start
    float size;
    bool bold;
    QRgb color;
    QRgb dot;                   // Poi
    QChar sign;                 // Poi: letter in the dot

    bool operator<(const Label &o) const
    {
        if (priority != o.priority) return priority < o.priority;
        if (text != o.text) return text < o.text;
        if (worldX != o.worldX) return worldX < o.worldX;
        return worldY < o.worldY;
    }
};

struct PlacedGlyph { uint cp; QPointF at; double angle; };

double lineLength(const QVector<QPointF> &l)
{
    double d = 0;
    for (int i = 1; i < l.size(); ++i) {
        const QPointF v = l.at(i) - l.at(i - 1);
        d += qSqrt(v.x() * v.x() + v.y() * v.y());
    }
    return d;
}

bool pointAt(const QVector<QPointF> &l, double dist, QPointF *at, double *angle)
{
    for (int i = 1; i < l.size(); ++i) {
        const QPointF v = l.at(i) - l.at(i - 1);
        const double n = qSqrt(v.x() * v.x() + v.y() * v.y());
        if (n > 0 && dist <= n) {
            *at = l.at(i - 1) + v * (dist / n);
            *angle = qAtan2(v.y(), v.x());
            return true;
        }
        dist -= n;
    }
    return false;
}

double angleBetween(double a, double b)
{
    double d = qAbs(a - b);
    while (d > 2 * M_PI) d -= 2 * M_PI;
    return d > M_PI ? 2 * M_PI - d : d;
}

// Letters along the line, always readable left to right. False: too short or too bent.
bool layAlong(const Label &l, Glyphs &font, QVector<PlacedGlyph> *out)
{
    const double width = font.width(l.text) * l.size;
    double start = l.lineAt - width / 2;
    if (start < 2) return false;
    QPointF a, b;
    double angle = 0;
    if (!pointAt(l.line, start, &a, &angle) || !pointAt(l.line, start + width, &b, &angle)) return false;
    QVector<QPointF> line = l.line;
    if (b.x() < a.x()) {
        start = lineLength(l.line) - (start + width);
        for (int i = 0, j = line.size() - 1; i < j; ++i, --j) qSwap(line[i], line[j]);
    }
    double dist = start, previous = 0;
    for (int i = 0; i < l.text.size(); ++i) {
        PlacedGlyph g;
        g.cp = l.text.at(i).unicode();
        const double advance = font.glyph(g.cp).advance * l.size;
        QPointF mid;
        if (!pointAt(line, dist + advance / 2, &mid, &g.angle)) return false;
        if (i > 0 && angleBetween(g.angle, previous) > 0.45) return false;
        previous = g.angle;
        // From the middle of the letter to its origin; the text is centred on the line.
        const double c = qCos(g.angle), s = qSin(g.angle), down = 0.34 * l.size;
        g.at = QPointF(mid.x() - c * advance / 2 - s * down, mid.y() - s * advance / 2 + c * down);
        out->append(g);
        dist += advance;
    }
    return true;
}

void drawGlyphs(QPainter &p, Glyphs &font, const QVector<PlacedGlyph> &glyphs, float size, QRgb color, QRgb halo, double haloWidth)
{
    QPainterPath path;
    path.setFillRule(Qt::WindingFill);
    for (int i = 0; i < glyphs.size(); ++i) {
        const PlacedGlyph &g = glyphs.at(i);
        QTransform t;
        t.translate(g.at.x(), g.at.y());
        t.rotateRadians(g.angle);
        t.scale(size, size);
        path.addPath(t.map(font.glyph(g.cp).path));
    }
    if (haloWidth > 0) {
        p.setPen(QPen(QColor::fromRgba(halo), haloWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }
    p.setPen(Qt::NoPen);
    p.setBrush(QColor::fromRgba(color));
    p.drawPath(path);
}

// Up to two lines when the name is long.
QStringList wrapped(const QString &text)
{
    if (text.size() <= 16) return QStringList(text);
    int best = -1;
    for (int i = 1; i + 1 < text.size(); ++i)
        if (text.at(i) == ' ' && (best < 0 || qAbs(i - text.size() / 2) < qAbs(best - text.size() / 2))) best = i;
    if (best < 0) return QStringList(text);
    return QStringList() << text.left(best) << text.mid(best + 1);
}

void drawText(QPainter &p, Glyphs &font, const QStringList &lines, const QPointF &centre, float size, QRgb color, QRgb halo, double haloWidth)
{
    QVector<PlacedGlyph> glyphs;
    const double step = size * 1.15;
    for (int n = 0; n < lines.size(); ++n) {
        double x = centre.x() - font.width(lines.at(n)) * size / 2;
        const double y = centre.y() + size * 0.36 + (n - (lines.size() - 1) / 2.0) * step;
        for (int i = 0; i < lines.at(n).size(); ++i) {
            PlacedGlyph g;
            g.cp = lines.at(n).at(i).unicode();
            g.at = QPointF(x, y);
            g.angle = 0;
            glyphs.append(g);
            x += font.glyph(g.cp).advance * size;
        }
    }
    drawGlyphs(p, font, glyphs, size, color, halo, haloWidth);
}

QRectF textBox(Glyphs &font, const QStringList &lines, const QPointF &centre, float size)
{
    double w = 0;
    for (int i = 0; i < lines.size(); ++i) w = qMax(w, double(font.width(lines.at(i)) * size));
    const double h = lines.size() * size * 1.15;
    return QRectF(centre.x() - w / 2, centre.y() - h / 2, w, h);
}

// Places: how early a name shows and how big it is.
bool placeStyle(const VectorFeature &f, int z, const Palette &p, Label *l)
{
    l->bold = false;
    l->color = p.text;
    if (f.kind == "country") {
        if (z > 7) return false;
        l->size = 30; l->bold = true; l->priority = 0; l->color = p.textSoft;
        return true;
    }
    if (f.kind == "region") return false;
    const int rank = int(f.rank);       // 0..17 by population
    if (f.detail == "city" || f.detail == "town") {
        const bool city = f.detail == "city";
        if (z > (city ? 14 : 15)) return false;
        l->size = qBound(22.0f, (city ? 20.0f : 14.0f) + rank * 0.9f + (z - 8) * 1.2f, 46.0f);
        l->bold = city;
        l->priority = 20 - qMin(18, rank) - (f.capital ? 1 : 0);
        return true;
    }
    if (f.detail == "village" || f.detail == "hamlet" || f.detail == "locality" || f.detail == "isolated_dwelling" || f.detail == "farm") {
        const bool village = f.detail == "village";
        if (z < (village ? 10 : 13)) return false;
        l->size = village ? 25 : 21;
        l->priority = village ? 30 : 60;
        if (!village) l->color = p.textSoft;
        return true;
    }
    // Suburbs, quarters, neighbourhoods.
    const bool big = f.kind == "macrohood" || f.detail == "suburb" || f.detail == "quarter";
    if (z < (big ? 11 : 14) || z > 16) return false;
    l->size = big ? 25 : 22;
    l->priority = big ? 35 : 45;
    l->color = p.textSoft;
    return true;
}

struct PoiStyle { const char *kind; int minZoom; QRgb color; char sign; bool name; };

// In order of importance.
const PoiStyle kPois[] = {
    { "aerodrome", 10, 0xff5b6f9a, 'A', true },
    { "station", 13, 0xff3d5a99, 'S', true },
    { "hospital", 13, 0xffc62828, 'H', true },
    { "subway_entrance", 16, 0xff3d5a99, 'M', false },
    { "fuel", 14, 0xff5d4037, 'F', true },
    { "charging_station", 16, 0xff2e7d32, 'E', false },
    { "police", 15, 0xff283593, 'P', true },
    { "pharmacy", 15, 0xff2e7d32, '+', true },
    { "castle", 14, 0xff8d6e63, 0, true },
    { "museum", 15, 0xff8d6e63, 0, true },
    { "attraction", 15, 0xff8d6e63, 0, true },
    { "peak", 13, 0xff8d6e63, 0, true },
    { "viewpoint", 15, 0xff8d6e63, 0, true },
    { "stadium", 14, 0xff558b2f, 0, true },
    { "zoo", 14, 0xff558b2f, 0, true },
    { "park", 15, 0xff558b2f, 0, true },
    { "mall", 14, 0xff8e44ad, 0, true },
    { "supermarket", 16, 0xff8e44ad, 0, true },
    { "university", 15, 0xff6d6d6d, 0, true },
    { "townhall", 15, 0xff6d6d6d, 0, true },
    { "theatre", 16, 0xff6d6d6d, 0, true },
    { "camp_site", 14, 0xff558b2f, 0, true },
    { "marina", 14, 0xff3d5a99, 0, true },
    { "ferry_terminal", 14, 0xff3d5a99, 0, true },
    { "parking", 16, 0xff1e6fc0, 'P', false },
    { "tram_stop", 16, 0xff3d5a99, 'T', true },
    { "bus_stop", 17, 0xff3d5a99, 'B', true },
    { "hotel", 16, 0xff00838f, 0, true },
    { "post_office", 16, 0xff6d6d6d, 0, true },
    { "bank", 17, 0xff6d6d6d, 0, true },
    { "place_of_worship", 16, 0xff6d6d6d, 0, true },
    { "restaurant", 17, 0xffd2691e, 0, true },
    { "cafe", 17, 0xffd2691e, 0, true },
    { "fast_food", 17, 0xffd2691e, 0, true },
    { "atm", 18, 0xff6d6d6d, 0, false },
    { "toilets", 17, 0xff6d6d6d, 'W', false },
    { "drinking_water", 18, 0xff1e6fc0, 0, false }
};

int poiStyle(const QByteArray &kind)
{
    for (int i = 0; i < int(sizeof(kPois) / sizeof(kPois[0])); ++i)
        if (kind == kPois[i].kind) return i;
    return -1;
}

class LabelCollector
{
public:
    LabelCollector(int z, int x, int y, const Palette &p) : m_z(z), m_x(x), m_y(y), m_p(p) {}

    void add(const Source &src)
    {
        const VectorLayer *l = src.tile->layer("places");
        if (l) places(*l, src.placement(l->extent, m_z, m_x, m_y));
        l = src.tile->layer("water");
        if (l) water(*l, src.placement(l->extent, m_z, m_x, m_y));
        l = src.tile->layer("roads");
        if (l) roads(*l, src.placement(l->extent, m_z, m_x, m_y));
        l = src.tile->layer("pois");
        if (l && m_z >= 10) pois(*l, src.placement(l->extent, m_z, m_x, m_y));
        l = src.tile->layer("buildings");
        if (l && m_z >= 17) houseNumbers(*l, src.placement(l->extent, m_z, m_x, m_y));
    }

    QVector<Label> labels;

private:
    // Names up to one tile away can reach into this one or push others aside.
    bool near(const QPointF &p) const
    {
        return p.x() > -kSize && p.y() > -kSize && p.x() < 2 * kSize && p.y() < 2 * kSize;
    }

    // Points on a tile edge come with both neighbours: keep the owner's copy.
    static bool owned(const QPoint &p, int extent) { return p.x() >= 0 && p.y() >= 0 && p.x() < extent && p.y() < extent; }

    Label make(int kind, const QPointF &at) const
    {
        Label l;
        l.kind = kind;
        l.priority = 100;
        l.at = at;
        l.worldX = qint64(qFloor(double(m_x) * kSize + at.x() + 0.5));
        l.worldY = qint64(qFloor(double(m_y) * kSize + at.y() + 0.5));
        l.lineAt = 0;
        l.size = 22;
        l.bold = false;
        l.color = m_p.text;
        l.dot = 0;
        return l;
    }

    void places(const VectorLayer &layer, const Placement &pl)
    {
        for (int i = 0; i < layer.features.size(); ++i) {
            const VectorFeature &f = layer.features.at(i);
            if (f.geometry != VectorFeature::Point || f.name.isEmpty()) continue;
            const QPoint pt = f.parts.at(0).at(0);
            const QPointF at = pl.map(pt);
            if (!owned(pt, layer.extent) || !near(at)) continue;
            Label l = make(Label::Flat, at);
            if (!placeStyle(f, m_z, m_p, &l)) continue;
            l.text = QString::fromUtf8(f.name);
            labels.append(l);
        }
    }

    void water(const VectorLayer &layer, const Placement &pl)
    {
        for (int i = 0; i < layer.features.size(); ++i) {
            const VectorFeature &f = layer.features.at(i);
            if (f.name.isEmpty()) continue;
            if (f.geometry == VectorFeature::Point) {
                const QPoint pt = f.parts.at(0).at(0);
                const QPointF at = pl.map(pt);
                if (m_z < 9 || !owned(pt, layer.extent) || !near(at)) continue;
                Label l = make(Label::Flat, at);
                l.text = QString::fromUtf8(f.name);
                l.size = 23;
                l.color = m_p.waterText;
                l.priority = 40;
                labels.append(l);
            } else if (f.geometry == VectorFeature::Line && m_z >= (f.kind == "river" ? 11 : 14)) {
                along(f, pl, QString::fromUtf8(f.name), 22, m_p.waterText, 55, 700);
            }
        }
    }

    void roads(const VectorLayer &layer, const Placement &pl)
    {
        for (int i = 0; i < layer.features.size(); ++i) {
            const VectorFeature &f = layer.features.at(i);
            if (f.geometry != VectorFeature::Line) continue;
            bool link = false;
            const RoadClass c = roadClass(f, &link);
            if (c == NoRoad || c == Rail || link || m_z < roadMinZoom(c)) continue;
            if (!f.ref.isEmpty() && c <= Tertiary && m_z >= (c <= Trunk ? 7 : c == Primary ? 9 : 11)) {
                const QString ref = QString::fromUtf8(f.ref).section(';', 0, 0).trimmed();
                if (ref.size() <= 8) shields(f, pl, ref, 15 + c);
            }
            if (f.name.isEmpty() || m_z < (c <= Secondary ? 13 : c <= Minor ? 14 : 16)) continue;
            const float size = m_z >= 17 ? 27 : m_z >= 15 ? 25 : 22;
            along(f, pl, QString::fromUtf8(f.name), c >= Service ? size - 3 : size,
                  c >= Service ? m_p.textSoft : m_p.text, 65 + c, 420);
        }
    }

    // Candidates are laid out from the source geometry alone, so that neighbouring
    // tiles come to the same positions.
    void along(const VectorFeature &f, const Placement &pl, const QString &text, float size, QRgb color, int priority, double every)
    {
        for (int i = 0; i < f.parts.size(); ++i) {
            QVector<QPointF> line;
            line.reserve(f.parts.at(i).size());
            for (int k = 0; k < f.parts.at(i).size(); ++k) line.append(pl.map(f.parts.at(i).at(k)));
            const double length = lineLength(line);
            if (length < text.size() * size * 0.5) continue;
            const int n = qMax(1, int(length / every));
            for (int k = 0; k < n && k < 200; ++k) {
                const double d = length * (k + 0.5) / n;
                QPointF at;
                double angle;
                if (!pointAt(line, d, &at, &angle) || !near(at)) continue;
                Label l = make(Label::Along, at);
                l.text = text;
                l.line = line;
                l.lineAt = d;
                l.size = size;
                l.color = color;
                l.priority = priority;
                labels.append(l);
            }
        }
    }

    void shields(const VectorFeature &f, const Placement &pl, const QString &ref, int priority)
    {
        for (int i = 0; i < f.parts.size(); ++i) {
            QVector<QPointF> line;
            for (int k = 0; k < f.parts.at(i).size(); ++k) line.append(pl.map(f.parts.at(i).at(k)));
            const double length = lineLength(line);
            if (length < 60) continue;
            const int n = qMax(1, int(length / 500));
            for (int k = 0; k < n && k < 100; ++k) {
                QPointF at;
                double angle;
                if (!pointAt(line, length * (k + 0.25) / n, &at, &angle) || !near(at)) continue;
                Label l = make(Label::Shield, at);
                l.text = ref;
                l.size = 20;
                l.bold = true;
                l.priority = priority + 25;
                labels.append(l);
            }
        }
    }

    void pois(const VectorLayer &layer, const Placement &pl)
    {
        for (int i = 0; i < layer.features.size(); ++i) {
            const VectorFeature &f = layer.features.at(i);
            if (f.geometry != VectorFeature::Point) continue;
            const int style = poiStyle(f.kind);
            if (style < 0 || m_z < kPois[style].minZoom || m_z + 1 < f.minZoom) continue;
            const QPoint pt = f.parts.at(0).at(0);
            const QPointF at = pl.map(pt);
            if (!owned(pt, layer.extent) || !near(at)) continue;
            Label l = make(Label::Poi, at);
            if (kPois[style].name) l.text = QString::fromUtf8(f.name);
            l.size = 20;
            l.dot = kPois[style].color;
            l.sign = QChar(kPois[style].sign);
            l.priority = 80 + style;
            l.color = m_p.textSoft;
            labels.append(l);
        }
    }

    void houseNumbers(const VectorLayer &layer, const Placement &pl)
    {
        for (int i = 0; i < layer.features.size(); ++i) {
            const VectorFeature &f = layer.features.at(i);
            if (f.geometry != VectorFeature::Point || f.name.isEmpty() || f.name.size() > 8) continue;
            const QPoint pt = f.parts.at(0).at(0);
            const QPointF at = pl.map(pt);
            if (!owned(pt, layer.extent) || !near(at)) continue;
            Label l = make(Label::Flat, at);
            l.text = QString::fromUtf8(f.name);
            l.size = 18;
            l.priority = 200;
            l.color = m_p.textSoft;
            labels.append(l);
        }
    }

    int m_z, m_x, m_y;
    const Palette &m_p;
};

bool free(const QList<QRectF> &taken, const QRectF &r)
{
    for (int i = 0; i < taken.size(); ++i)
        if (taken.at(i).intersects(r)) return false;
    return true;
}

void drawLabels(QPainter &p, QVector<Label> &labels, Glyphs &regular, Glyphs &bold, const Palette &pal)
{
    qSort(labels.begin(), labels.end());
    const QRectF tile(0, 0, kSize, kSize);
    QList<QRectF> taken;
    QHash<QString, QList<QPointF> > shown;      // the same street name again only further on
    for (int i = 0; i < labels.size(); ++i) {
        const Label &l = labels.at(i);
        Glyphs &font = l.bold ? bold : regular;
        if (l.kind == Label::Along || l.kind == Label::Shield) {
            const QString key = l.text + QChar(l.kind);
            const double apart = l.kind == Label::Shield ? 320 : 300;
            const QList<QPointF> before = shown.value(key);
            bool close = false;
            for (int k = 0; k < before.size() && !close; ++k) {
                const QPointF d = before.at(k) - l.at;
                close = d.x() * d.x() + d.y() * d.y() < apart * apart;
            }
            if (close) continue;
        }
        if (l.kind == Label::Along) {
            QVector<PlacedGlyph> glyphs;
            if (!layAlong(l, font, &glyphs)) continue;
            QList<QRectF> boxes;
            bool ok = true, touches = false;
            for (int k = 0; k < glyphs.size() && ok; ++k) {
                const QRectF box(glyphs.at(k).at.x() - l.size * 0.3, glyphs.at(k).at.y() - l.size * 0.8, l.size * 0.9, l.size);
                ok = free(taken, box);
                boxes << box;
                touches = touches || box.adjusted(-4, -4, 4, 4).intersects(tile);
            }
            if (!ok) continue;
            taken += boxes;
            shown[l.text + QChar(l.kind)].append(l.at);
            if (touches) drawGlyphs(p, font, glyphs, l.size, l.color, pal.halo, 5);
            continue;
        }
        const QStringList lines = l.kind == Label::Shield || l.text.isEmpty() ? QStringList(l.text) : wrapped(l.text);
        if (l.kind == Label::Shield) {
            const QRectF box = textBox(font, lines, l.at, l.size).adjusted(-7, -2, 7, 2);
            if (!free(taken, box.adjusted(-6, -6, 6, 6))) continue;
            taken << box;
            shown[l.text + QChar(l.kind)].append(l.at);
            if (!box.adjusted(-2, -2, 2, 2).intersects(tile)) continue;
            p.setPen(QPen(QColor::fromRgba(pal.shieldText), 1.6));
            p.setBrush(QColor::fromRgba(pal.shield));
            p.drawRoundedRect(box, 5, 5);
            drawText(p, font, lines, l.at, l.size, pal.shieldText, 0, 0);
            continue;
        }
        if (l.kind == Label::Poi) {
            const double r = l.sign.unicode() ? 12 : 7;
            const QRectF dot(l.at.x() - r, l.at.y() - r, 2 * r, 2 * r);
            if (!free(taken, dot.adjusted(-3, -3, 3, 3))) continue;
            taken << dot;
            if (dot.adjusted(-2, -2, 2, 2).intersects(tile)) {
                p.setPen(QPen(QColor::fromRgba(pal.halo), 2));
                p.setBrush(QColor::fromRgba(l.dot));
                p.drawEllipse(dot);
                if (l.sign.unicode())
                    drawText(p, bold, QStringList(QString(l.sign)), l.at, 17, 0xffffffff, 0, 0);
            }
            if (l.text.isEmpty()) continue;
            const QPointF below(l.at.x(), l.at.y() + r + 3 + lines.size() * l.size * 0.575);
            const QRectF box = textBox(font, lines, below, l.size);
            if (!free(taken, box)) continue;
            taken << box;
            if (box.adjusted(-4, -4, 4, 4).intersects(tile))
                drawText(p, font, lines, below, l.size, l.color, pal.halo, 5);
            continue;
        }
        const QRectF box = textBox(font, lines, l.at, l.size);
        if (!free(taken, box.adjusted(-4, -2, 4, 2))) continue;
        taken << box;
        if (box.adjusted(-4, -4, 4, 4).intersects(tile))
            drawText(p, font, lines, l.at, l.size, l.color, pal.halo, l.size > 30 ? 7 : 5);
    }
}

// ------------------------------------------------------------------ areas and lines

void drawAreas(QPainter &p, const Source &src, int z, int x, int y, const Palette &pal)
{
    p.setPen(Qt::NoPen);
    const VectorLayer *l = src.tile->layer("landuse");
    if (l) {
        const Placement pl = src.placement(l->extent, z, x, y);
        QVector<Drawn> list;
        for (int i = 0; i < l->features.size(); ++i) {
            const VectorFeature &f = l->features.at(i);
            Drawn d;
            d.color = 0;
            d.order = landuseOrder(f.kind, pal, z, &d.color);
            d.feature = &f;
            const QRectF r = pl.map(f.bounds);
            if (d.order >= 0 && f.geometry == VectorFeature::Polygon && r.width() * r.height() > 6 && onTile(f, pl, 1)) list.append(d);
        }
        qStableSort(list.begin(), list.end());
        for (int i = 0; i < list.size(); ++i) {
            p.setBrush(QColor::fromRgba(list.at(i).color));
            p.drawPath(featurePath(*list.at(i).feature, pl));
        }
    }
    l = src.tile->layer("water");
    if (l) {
        const Placement pl = src.placement(l->extent, z, x, y);
        for (int i = 0; i < l->features.size(); ++i) {
            const VectorFeature &f = l->features.at(i);
            if (!onTile(f, pl, 12)) continue;
            if (f.geometry == VectorFeature::Polygon) {
                p.setPen(Qt::NoPen);
                p.setBrush(QColor::fromRgba(pal.water));
                p.drawPath(featurePath(f, pl));
            } else if (f.geometry == VectorFeature::Line) {
                const bool river = f.kind == "river" || f.kind == "canal";
                if (z < (river ? 8 : 12)) continue;
                const double w = qMax(river ? 1.8 : 1.2, (river ? 14.0 : 5.0) * qPow(1.5, z - 17));
                p.setPen(QPen(QColor::fromRgba(pal.water), w, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                p.setBrush(Qt::NoBrush);
                p.drawPath(featurePath(f, pl));
            }
        }
    }
    l = src.tile->layer("buildings");
    if (l && z >= 14) {
        const Placement pl = src.placement(l->extent, z, x, y);
        if (z >= 16) p.setPen(QPen(QColor::fromRgba(pal.buildingEdge), 1.2)); else p.setPen(Qt::NoPen);
        p.setBrush(QColor::fromRgba(pal.building));
        for (int i = 0; i < l->features.size(); ++i) {
            const VectorFeature &f = l->features.at(i);
            if (f.geometry == VectorFeature::Polygon && onTile(f, pl, 2)) p.drawPath(featurePath(f, pl));
        }
    }
}

void drawRoads(QPainter &p, const Source &src, int z, int x, int y, const Palette &pal)
{
    p.setBrush(Qt::NoBrush);
    const VectorLayer *l = src.tile->layer("roads");
    if (l) {
        const Placement pl = src.placement(l->extent, z, x, y);
        QVector<DrawnRoad> list;
        for (int i = 0; i < l->features.size(); ++i) {
            const VectorFeature &f = l->features.at(i);
            if (f.geometry != VectorFeature::Line) continue;
            bool link = false;
            DrawnRoad d;
            d.cls = roadClass(f, &link);
            if (d.cls == NoRoad || z < roadMinZoom(d.cls) || (d.cls == Rail && f.tunnel)) continue;
            d.width = roadWidth(d.cls, link, z);
            if (!onTile(f, pl, d.width + 4)) continue;
            d.feature = &f;
            d.order = (f.tunnel ? 0 : f.bridge ? 40 : 20) + (d.cls == Rail ? 5 : NoRoad - d.cls) * 2 + (link ? 0 : 1);
            list.append(d);
        }
        qStableSort(list.begin(), list.end());
        // Level by level (tunnel, ground, bridge): all outlines, then all fills, so
        // that crossing roads join instead of cutting each other.
        for (int level = 0; level < 3; ++level) {
            for (int pass = 0; pass < 2; ++pass) {
                for (int i = 0; i < list.size(); ++i) {
                    const DrawnRoad &d = list.at(i);
                    if (d.order / 20 != level) continue;
                    QRgb fill, edge;
                    roadColors(pal, d.cls, &fill, &edge);
                    if (d.cls == Rail) {
                        if (pass == 0) continue;
                        p.setPen(QPen(QColor::fromRgba(pal.rail), qMax(1.4, d.width), Qt::SolidLine, Qt::FlatCap, Qt::RoundJoin));
                        const QPainterPath path = featurePath(*d.feature, pl);
                        p.drawPath(path);
                        if (z >= 14 && d.feature->detail == "rail") {
                            QPen ties(QColor::fromRgba(pal.rail), d.width + 6);
                            ties.setCapStyle(Qt::FlatCap);
                            ties.setDashPattern(QVector<qreal>() << 2.0 / (d.width + 6) << 14.0 / (d.width + 6));
                            p.setPen(ties);
                            p.drawPath(path);
                        }
                        continue;
                    }
                    if (d.cls == PathRoad) {
                        if (pass == 0) continue;
                        QPen dots(QColor::fromRgba(pal.path), qMin(4.0, qMax(2.0, d.width * 0.6)));
                        dots.setCapStyle(Qt::FlatCap);
                        dots.setDashPattern(QVector<qreal>() << 3 << 2);
                        p.setPen(dots);
                        p.drawPath(featurePath(*d.feature, pl));
                        continue;
                    }
                    const bool outlined = z >= 13 || d.cls <= Trunk;
                    if (pass == 0) {
                        if (!outlined) continue;
                        QPen pen(QColor::fromRgba(edge), d.width + (d.width > 8 ? 4 : 2.4), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
                        if (d.feature->tunnel && z >= 14) {
                            pen.setCapStyle(Qt::FlatCap);
                            pen.setDashPattern(QVector<qreal>() << 8.0 / pen.widthF() << 5.0 / pen.widthF());
                        }
                        p.setPen(pen);
                    } else {
                        // Without an outline the pale fill would vanish on the land colour.
                        QColor c = QColor::fromRgba(outlined || d.cls < Tertiary ? fill : edge);
                        if (d.feature->tunnel) c.setAlpha(150);
                        p.setPen(QPen(c, d.width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                    }
                    p.drawPath(featurePath(*d.feature, pl));
                }
            }
        }
    }
    l = src.tile->layer("boundaries");
    if (l) {
        const Placement pl = src.placement(l->extent, z, x, y);
        for (int i = 0; i < l->features.size(); ++i) {
            const VectorFeature &f = l->features.at(i);
            if (f.kind != "country" || f.geometry != VectorFeature::Line || !onTile(f, pl, 4)) continue;
            QPen pen(QColor::fromRgba(pal.border), 3);
            pen.setDashPattern(QVector<qreal>() << 5 << 2 << 1 << 2);
            p.setPen(pen);
            p.drawPath(featurePath(f, pl));
        }
    }
}

quint64 cacheKey(int z, int x, int y) { return (quint64(z) << 48) | (quint64(x) << 24) | quint64(y); }

} // namespace

// ------------------------------------------------------------------ renderer

TileRenderer::TileRenderer() : m_detailZoom(kMaxDetailZoom) {}

TileRenderer::~TileRenderer() { qDeleteAll(m_packs); }

bool TileRenderer::loadFonts(const QString &dir)
{
    const bool regular = m_regular.load(dir + "/map-Regular.ttf");
    return m_bold.load(dir + "/map-Bold.ttf") && regular;
}

void TileRenderer::dropCache()
{
    m_cache.clear();
    m_cacheOrder.clear();
}

void TileRenderer::setPacks(const QStringList &paths)
{
    qDeleteAll(m_packs);
    m_packs.clear();
    m_detailZoom = kMaxDetailZoom;
    dropCache();
    for (int i = 0; i < paths.size(); ++i) {
        PmTiles *pack = new PmTiles;
        if (!pack->open(paths.at(i))) { delete pack; continue; }
        m_packs << pack;
        m_detailZoom = qMin(m_detailZoom, pack->maxZoom());
    }
}

TileRenderer::TilePtr TileRenderer::load(int z, int x, int y)
{
    if (y < 0 || y >= (1 << z)) return TilePtr();
    x &= (1 << z) - 1;
    const quint64 key = cacheKey(z, x, y);
    if (m_cache.contains(key)) {
        m_cacheOrder.removeOne(key);
        m_cacheOrder.append(key);
        return m_cache.value(key);
    }
    TilePtr tile;
    for (int i = 0; i < m_packs.size() && !tile; ++i) {
        QByteArray data;
        if (!m_packs.at(i)->tile(z, x, y, &data)) continue;
        tile = TilePtr(new VectorTile);
        tile->parse(data);      // of a damaged tile the readable part is drawn
    }
    m_cache.insert(key, tile);
    m_cacheOrder.append(key);
    while (m_cacheOrder.size() > kCachedTiles) m_cache.remove(m_cacheOrder.takeFirst());
    return tile;
}

TileRenderer::TilePtr TileRenderer::source(int z, int x, int y, bool onlyDetailed, int *sz)
{
    const int least = onlyDetailed ? qMin(z, m_detailZoom) : 0;
    TilePtr tile;
    for (*sz = qMin(z, kMaxDetailZoom); *sz >= least; --*sz) {
        tile = load(*sz, x >> (z - *sz), y >> (z - *sz));
        if (tile) break;
    }
    return tile;
}

bool TileRenderer::covers(int z, int x, int y)
{
    int sz = 0;
    return !source(z, x, y, true, &sz).isNull();
}

QImage TileRenderer::render(int z, int x, int y, bool night, bool onlyDetailed)
{
    int sz = 0;
    const TilePtr own = source(z, x, y, onlyDetailed, &sz);
    if (!own) return QImage();
    const Palette &pal = night ? kNight : kDay;

    Source src;
    src.tile = own;
    src.z = sz;
    src.x = x >> (z - sz);
    src.y = y >> (z - sz);

    QImage img(kSize, kSize, QImage::Format_RGB32);
    img.fill(pal.land);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    drawAreas(p, src, z, x, y, pal);
    drawRoads(p, src, z, x, y, pal);

    if (m_regular.valid() && m_bold.valid()) {
        // Names cross tile edges, so the neighbours' labels take part too.
        LabelCollector labels(z, x, y, pal);
        QSet<quint64> seen;
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const int nx = x + dx, ny = y + dy;
                if (ny < 0 || ny >= (1 << z) || nx < 0 || nx >= (1 << z)) continue;
                Source s;
                s.z = sz;
                s.x = nx >> (z - sz);
                s.y = ny >> (z - sz);
                const quint64 key = cacheKey(s.z, s.x, s.y);
                if (seen.contains(key)) continue;
                seen.insert(key);
                s.tile = load(s.z, s.x, s.y);
                if (s.tile) labels.add(s);
            }
        }
        drawLabels(p, labels.labels, m_regular, m_bold, pal);
    }
    p.end();
    return img;
}
