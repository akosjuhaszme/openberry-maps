#ifndef TILERENDERER_HPP_
#define TILERENDERER_HPP_

#include "glyphs.hpp"
#include "pmtiles.hpp"
#include "vectortile.hpp"

#include <QHash>
#include <QList>
#include <QSharedPointer>
#include <QString>
#include <QStringList>
#include <QtGui/QImage>

// Draws 512 px map tiles from the downloaded map packs, in a day and a night style.
// Uses only QImage/QPainter, so it runs on a worker thread; one thread at a time.
class TileRenderer
{
public:
    TileRenderer();
    ~TileRenderer();

    // fontDir holds map-Regular.ttf and map-Bold.ttf.
    bool loadFonts(const QString &fontDir);
    void setPacks(const QStringList &paths);
    bool hasPacks() const { return !m_packs.isEmpty(); }

    // Whether a pack has this area in detail (not just the coarse world around it).
    bool covers(int z, int x, int y);

    // Null when no pack has anything here. Outside a pack's detailed area its
    // coarse low zoom data is stretched, unless onlyDetailed is set.
    QImage render(int z, int x, int y, bool night, bool onlyDetailed);

private:
    TileRenderer(const TileRenderer &);
    TileRenderer &operator=(const TileRenderer &);

    typedef QSharedPointer<VectorTile> TilePtr;
    TilePtr load(int z, int x, int y);          // null when no pack has it
    // The source tile for a map tile, *sz its zoom. Null when there is none.
    TilePtr source(int z, int x, int y, bool onlyDetailed, int *sz);
    void dropCache();

    QList<PmTiles *> m_packs;
    int m_detailZoom;                           // the least detailed pack's last level
    Glyphs m_regular, m_bold;
    QHash<quint64, TilePtr> m_cache;            // null entries: known to be missing
    QList<quint64> m_cacheOrder;                // least recently used first
};

#endif /* TILERENDERER_HPP_ */
