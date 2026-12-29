#include "pmtiles.hpp"

#include <cstdarg>
#include <cstring>
#ifdef __QNX__
namespace std { using ::va_list; }     // the QNX zlib.h expects it there, <cstdarg> has it global only
#endif
#include <zlib.h>

namespace {

const int kHeaderSize = 127;
const quint64 kMaxDirectory = 4 * 1024 * 1024;   // bytes, zipped
const quint64 kMaxTile = 8 * 1024 * 1024;
const int kMaxUnzipped = 32 * 1024 * 1024;
const int kMaxLeavesKept = 16;

quint64 le64(const uchar *p)
{
    quint64 v = 0;
    for (int i = 7; i >= 0; --i) v = (v << 8) | p[i];
    return v;
}

bool readVarint(const uchar *&p, const uchar *end, quint64 *out)
{
    quint64 v = 0;
    for (int shift = 0; shift < 64 && p < end; shift += 7) {
        const uchar c = *p++;
        v |= quint64(c & 127) << shift;
        if (c < 128) { *out = v; return true; }
    }
    return false;
}

} // namespace

PmTiles::PmTiles() :
    m_rootOffset(0), m_rootLength(0), m_leafOffset(0), m_leafLength(0), m_dataOffset(0), m_dataLength(0),
    m_minZoom(0), m_maxZoom(-1)
{
}

bool PmTiles::open(const QString &path)
{
    m_file.close();
    m_root.clear();
    m_leaves.clear();
    m_maxZoom = -1;
    m_error.clear();
    m_file.setFileName(path);
    if (!m_file.open(QIODevice::ReadOnly)) { m_error = m_file.errorString(); return false; }
    QByteArray h = m_file.read(kHeaderSize);
    const uchar *p = reinterpret_cast<const uchar *>(h.constData());
    if (h.size() < kHeaderSize || memcmp(p, "PMTiles", 7) != 0 || p[7] != 3) {
        m_error = "not a PMTiles v3 file";
        return false;
    }
    m_rootOffset = le64(p + 8);
    m_rootLength = le64(p + 16);
    m_leafOffset = le64(p + 40);
    m_leafLength = le64(p + 48);
    m_dataOffset = le64(p + 56);
    m_dataLength = le64(p + 64);
    // 2 = gzip for directories and tiles, tile type 1 = MVT.
    if (p[97] != 2 || p[98] != 2 || p[99] != 1) { m_error = "unsupported compression or tile type"; return false; }
    const quint64 size = quint64(m_file.size());
    if (m_dataOffset > size || m_dataLength > size - m_dataOffset) { m_error = "file is cut short"; return false; }
    if (!directory(m_rootOffset, m_rootLength, &m_root)) { m_error = "bad directory"; return false; }
    m_minZoom = p[100];
    m_maxZoom = p[101];
    return true;
}

// Zoom levels one after the other, each along a Hilbert curve.
quint64 PmTiles::tileId(int z, int x, int y)
{
    quint64 id = 0;
    for (int i = 0; i < z; ++i) id += quint64(1) << (2 * i);
    for (int s = z - 1; s >= 0; --s) {
        const int half = 1 << s;
        const int rx = (x & half) ? 1 : 0, ry = (y & half) ? 1 : 0;
        id += quint64((3 * rx) ^ ry) << (2 * s);
        if (!ry) {
            if (rx) { x = half - 1 - (x & (half - 1)); y = half - 1 - (y & (half - 1)); }
            qSwap(x, y);
        }
    }
    return id;
}

bool PmTiles::readAt(quint64 offset, quint64 length, QByteArray *out)
{
    if (!m_file.seek(qint64(offset))) return false;
    *out = m_file.read(qint64(length));
    return quint64(out->size()) == length;
}

bool PmTiles::gunzip(const QByteArray &in, QByteArray *out)
{
    z_stream s;
    memset(&s, 0, sizeof(s));
    if (inflateInit2(&s, 15 + 16) != Z_OK) return false;
    s.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(in.constData()));
    s.avail_in = uInt(in.size());
    out->resize(qMax(4096, in.size() * 3));
    int used = 0, ret = Z_OK;
    while (ret == Z_OK) {
        if (used == out->size()) {
            if (out->size() >= kMaxUnzipped) break;
            out->resize(out->size() * 2);
        }
        s.next_out = reinterpret_cast<Bytef *>(out->data() + used);
        s.avail_out = uInt(out->size() - used);
        ret = inflate(&s, Z_NO_FLUSH);
        used = out->size() - int(s.avail_out);
        if (ret == Z_OK && s.avail_in == 0 && s.avail_out > 0) break;   // cut short
    }
    inflateEnd(&s);
    out->resize(used);
    return ret == Z_STREAM_END;
}

bool PmTiles::parseDirectory(const QByteArray &raw, QVector<Entry> *out)
{
    const uchar *p = reinterpret_cast<const uchar *>(raw.constData());
    const uchar *end = p + raw.size();
    quint64 n = 0, v = 0, last = 0;
    if (!readVarint(p, end, &n) || n > quint64(raw.size())) return false;
    out->resize(int(n));
    for (int i = 0; i < out->size(); ++i) {
        if (!readVarint(p, end, &v)) return false;
        last += v;
        (*out)[i].id = last;
    }
    for (int i = 0; i < out->size(); ++i) {
        if (!readVarint(p, end, &v)) return false;
        (*out)[i].run = quint32(v);
    }
    for (int i = 0; i < out->size(); ++i) {
        if (!readVarint(p, end, &v)) return false;
        (*out)[i].length = quint32(v);
    }
    for (int i = 0; i < out->size(); ++i) {
        if (!readVarint(p, end, &v)) return false;
        if (v == 0 && i == 0) return false;
        // 0 = right behind the previous entry.
        (*out)[i].offset = v ? v - 1 : out->at(i - 1).offset + out->at(i - 1).length;
    }
    return true;
}

bool PmTiles::directory(quint64 offset, quint64 length, QVector<Entry> *out)
{
    QByteArray zipped, raw;
    return length > 0 && length <= kMaxDirectory && readAt(offset, length, &zipped)
            && gunzip(zipped, &raw) && parseDirectory(raw, out);
}

bool PmTiles::tile(int z, int x, int y, QByteArray *out)
{
    if (z < m_minZoom || z > m_maxZoom || x < 0 || y < 0 || x >= (1 << z) || y >= (1 << z)) return false;
    const quint64 id = tileId(z, x, y);
    QVector<Entry> dir = m_root;
    for (int depth = 0; depth < 4; ++depth) {
        // Last entry with id <= the wanted one.
        int lo = 0, hi = dir.size();
        while (lo < hi) {
            const int mid = (lo + hi) / 2;
            if (dir.at(mid).id <= id) lo = mid + 1; else hi = mid;
        }
        if (lo == 0) return false;
        const Entry e = dir.at(lo - 1);
        if (e.run > 0) {
            if (id - e.id >= e.run) return false;
            if (e.offset > m_dataLength || e.length > m_dataLength - e.offset || e.length > kMaxTile) return false;
            QByteArray zipped;
            return readAt(m_dataOffset + e.offset, e.length, &zipped) && gunzip(zipped, out);
        }
        if (e.offset > m_leafLength || e.length > m_leafLength - e.offset) return false;
        if (!m_leaves.contains(e.offset)) {
            QVector<Entry> leaf;
            if (!directory(m_leafOffset + e.offset, e.length, &leaf)) return false;
            if (m_leaves.size() >= kMaxLeavesKept) m_leaves.clear();
            m_leaves.insert(e.offset, leaf);
        }
        dir = m_leaves.value(e.offset);
    }
    return false;
}
