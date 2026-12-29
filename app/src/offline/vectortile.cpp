#include "vectortile.hpp"

#include <cstring>

namespace {

// Protocol buffer reader over a byte range.
class Pb
{
public:
    explicit Pb(const uchar *p = 0, const uchar *end = 0) : m_p(p), m_end(end), m_ok(true), m_field(0), m_wire(0), m_value(0), m_data(0), m_size(0) {}

    bool next()
    {
        if (!m_ok || m_p >= m_end) return false;
        const quint64 tag = varint();
        if (!m_ok) return false;
        m_field = int(tag >> 3);
        m_wire = int(tag & 7);
        m_data = 0;
        m_size = 0;
        m_value = 0;
        if (m_wire == 0) {
            m_value = varint();
        } else {
            const quint64 size = m_wire == 2 ? varint() : m_wire == 5 ? 4 : m_wire == 1 ? 8 : quint64(-1);
            if (!m_ok || size > quint64(m_end - m_p)) { m_ok = false; return false; }
            m_data = m_p;
            m_size = int(size);
            m_p += size;
        }
        return m_ok;
    }

    quint64 varint()
    {
        quint64 v = 0;
        for (int shift = 0; shift < 64; shift += 7) {
            if (m_p >= m_end) break;
            const uchar c = *m_p++;
            v |= quint64(c & 127) << shift;
            if (c < 128) return v;
        }
        m_ok = false;
        return 0;
    }

    bool more() const { return m_ok && m_p < m_end; }
    bool ok() const { return m_ok; }
    int field() const { return m_field; }
    int wire() const { return m_wire; }
    quint64 value() const { return m_value; }
    Pb sub() const { return Pb(m_data, m_data + m_size); }
    QByteArray bytes() const { return QByteArray(reinterpret_cast<const char *>(m_data), m_size); }
    double real() const
    {
        if (m_wire == 5) { float f; memcpy(&f, m_data, 4); return f; }
        if (m_wire == 1) { double d; memcpy(&d, m_data, 8); return d; }
        return 0;
    }

private:
    const uchar *m_p, *m_end;
    bool m_ok;
    int m_field, m_wire;
    quint64 m_value;
    const uchar *m_data;
    int m_size;
};

struct Value
{
    Value() : number(0) {}
    QByteArray text;
    double number;
};

int zigzag(quint64 v) { return int(quint32(v >> 1) ^ (0u - quint32(v & 1))); }

Value readValue(Pb pb)
{
    Value v;
    while (pb.next()) {
        switch (pb.field()) {
        case 1: if (pb.wire() == 2) v.text = pb.bytes(); break;
        case 2: case 3: v.number = pb.real(); break;
        case 4: v.number = double(qint64(pb.value())); break;
        case 5: case 7: v.number = double(pb.value()); break;
        case 6: v.number = double(qint64(pb.value() >> 1) ^ -qint64(pb.value() & 1)); break;
        }
    }
    return v;
}

bool readGeometry(Pb pb, VectorFeature *f)
{
    int x = 0, y = 0;
    int left = 0, top = 0, right = 0, bottom = 0;
    bool any = false;
    QVector<QPoint> part;
    while (pb.more()) {
        const quint64 cmd = pb.varint();
        const int op = int(cmd & 7);
        int count = int(cmd >> 3);
        if (op == 7) {
            if (!part.isEmpty()) part.append(part.first());
            continue;
        }
        if (op != 1 && op != 2) return false;
        for (; count > 0 && pb.more(); --count) {
            x += zigzag(pb.varint());
            y += zigzag(pb.varint());
            if (!pb.ok() || qAbs(x) > (1 << 20) || qAbs(y) > (1 << 20)) return false;
            if (op == 1 && !part.isEmpty()) {
                f->parts.append(part);
                part.clear();
            }
            part.append(QPoint(x, y));
            if (!any) { left = right = x; top = bottom = y; any = true; }
            left = qMin(left, x); right = qMax(right, x);
            top = qMin(top, y); bottom = qMax(bottom, y);
        }
    }
    if (!part.isEmpty()) f->parts.append(part);
    f->bounds = QRect(QPoint(left, top), QPoint(right, bottom));
    return pb.ok();
}

bool readLayer(Pb pb, VectorLayer *layer)
{
    QVector<Pb> features;
    QVector<QByteArray> keys;
    QVector<Value> values;
    while (pb.next()) {
        if (pb.field() == 5) { layer->extent = qBound(256, int(pb.value()), 65536); continue; }
        if (pb.wire() != 2) continue;
        switch (pb.field()) {
        case 1: layer->name = pb.bytes(); break;
        case 2: features.append(pb.sub()); break;
        case 3: keys.append(pb.bytes()); break;
        case 4: values.append(readValue(pb.sub())); break;
        }
    }
    bool ok = pb.ok();
    layer->features.reserve(features.size());
    for (int i = 0; i < features.size(); ++i) {
        Pb fp = features.at(i);
        VectorFeature f;
        while (fp.next()) {
            if (fp.field() == 3 && fp.wire() == 0) f.geometry = int(fp.value());
            else if (fp.field() == 4 && fp.wire() == 2) { if (!readGeometry(fp.sub(), &f)) ok = false; }
            else if (fp.field() == 2 && fp.wire() == 2) {
                Pb tags = fp.sub();
                while (tags.more()) {
                    const quint64 k = tags.varint(), v = tags.varint();
                    if (!tags.ok() || k >= quint64(keys.size()) || v >= quint64(values.size())) { ok = false; break; }
                    const QByteArray &key = keys.at(int(k));
                    const Value &value = values.at(int(v));
                    if (key == "kind") f.kind = value.text;
                    else if (key == "kind_detail") f.detail = value.text;
                    else if (key == "name" || key == "addr_housenumber") f.name = value.text;
                    else if (key == "ref") f.ref = value.text;
                    else if (key == "population_rank") f.rank = value.number;
                    else if (key == "min_zoom") f.minZoom = value.number;
                    else if (key == "is_tunnel") f.tunnel = value.number != 0;
                    else if (key == "is_bridge") f.bridge = value.number != 0;
                    else if (key == "capital") f.capital = value.text == "yes";
                }
            }
        }
        if (!fp.ok()) ok = false;
        if (!f.parts.isEmpty()) layer->features.append(f);
    }
    return ok;
}

} // namespace

const VectorLayer *VectorTile::layer(const char *name) const
{
    for (int i = 0; i < layers.size(); ++i)
        if (layers.at(i).name == name) return &layers.at(i);
    return 0;
}

bool VectorTile::parse(const QByteArray &data)
{
    const uchar *p = reinterpret_cast<const uchar *>(data.constData());
    Pb pb(p, p + data.size());
    bool ok = true;
    layers.clear();
    while (pb.next()) {
        if (pb.field() != 3 || pb.wire() != 2) continue;
        VectorLayer layer;
        if (!readLayer(pb.sub(), &layer)) ok = false;
        layers.append(layer);
    }
    return ok && pb.ok();
}
