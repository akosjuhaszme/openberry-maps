#ifndef PMTILES_HPP_
#define PMTILES_HPP_

#include <QByteArray>
#include <QFile>
#include <QHash>
#include <QString>
#include <QVector>

// Read-only access to one PMTiles v3 archive (a map pack): a single file with
// gzipped vector tiles and a directory ordered along a Hilbert curve.
// Spec: https://github.com/protomaps/PMTiles/blob/main/spec/v3/spec.md
// Not thread-safe: used from the render thread only.
class PmTiles
{
public:
    PmTiles();

    bool open(const QString &path);      // false (see error()) when not a usable pack
    QString path() const { return m_file.fileName(); }
    QString error() const { return m_error; }
    int minZoom() const { return m_minZoom; }
    int maxZoom() const { return m_maxZoom; }

    // The unzipped vector tile; false when the pack has no such tile.
    bool tile(int z, int x, int y, QByteArray *out);

    static quint64 tileId(int z, int x, int y);
    static bool gunzip(const QByteArray &in, QByteArray *out);

private:
    struct Entry { quint64 id, offset; quint32 length, run; };

    bool readAt(quint64 offset, quint64 length, QByteArray *out);
    bool directory(quint64 offset, quint64 length, QVector<Entry> *out);
    static bool parseDirectory(const QByteArray &raw, QVector<Entry> *out);

    QFile m_file;
    QString m_error;
    quint64 m_rootOffset, m_rootLength, m_leafOffset, m_leafLength, m_dataOffset, m_dataLength;
    int m_minZoom, m_maxZoom;
    QVector<Entry> m_root;
    QHash<quint64, QVector<Entry> > m_leaves;   // by offset, a few at a time
};

#endif /* PMTILES_HPP_ */
