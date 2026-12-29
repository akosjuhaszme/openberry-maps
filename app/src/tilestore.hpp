#ifndef TILESTORE_HPP_
#define TILESTORE_HPP_

#include <QObject>
#include <QHash>
#include <QSet>
#include <QString>
#include <QByteArray>
#include <QStringList>

class OfflineTiles;
class TileFetcher;

// Configurable raster tile sources with a source-specific disk cache, and tiles drawn
// on the phone from a downloaded map pack (source "offline"). With a pack installed, the
// online sources fall back to it where the network fails and nothing is cached.
class TileStore : public QObject
{
    Q_OBJECT
public:
    explicit TileStore(QObject *parent = 0);
    virtual ~TileStore();

    static QString key(int z, int x, int y);

    // file:// URL of a fresh cached tile, or empty if it must be fetched.
    QString freshTileUrl(int z, int x, int y) const;
    // file:// URL of any cached copy, expired or not (shown while offline).
    QString cachedTileUrl(int z, int x, int y) const;
    // Asks for a tile (x already wrapped); tileReady() follows when available.
    void request(int z, int x, int y, int priority);
    // Tiles still on/near screen; anything else waiting in queue is dropped.
    void setWanted(const QSet<QString> &keys);

    QString status() const { return m_status; }
    QString tileSource() const { return m_source; }
    QString customTileUrl() const { return m_customUrl; }
    QString customTileAttribution() const { return m_customAttribution; }
    QString attribution() const;
    void setTileSource(const QString &source);
    void setCustomTileSource(const QString &url, const QString &attribution);
    void setStyle(const QString &style);
    QString style() const { return m_style; }
    // Downloaded map packs; stamp changes with them.
    void setOfflinePacks(const QStringList &paths, const QString &stamp);

signals:
    void tileReady(const QString &key, const QString &fileUrl, const QByteArray &imageData);
    void statusChanged(const QString &text);
    void sourceChanged();
    void retryNeeded();     // a tile failed for a passing reason: ask again later

private slots:
    void onFetched(const QString &key, int status, const QByteArray &body,
                   const QByteArray &etag, int maxAge, const QString &error);
    void onRendered(const QString &key, const QString &file, const QByteArray &png);

private:
    struct Want { int z, x, y, priority; };

    QString tilePath(int z, int x, int y) const;
    QString cacheId() const;
    QString requestStyle() const;
    QString rootFor(const QString &cacheId, const QString &style) const;
    QString urlTemplate() const;
    QString jobKey(const QString &tileKey, const QString &cacheId, const QString &style) const;
    void updateCacheRoot();
    void persistSource();
    bool readMeta(int z, int x, int y, qint64 *expiry, QByteArray *etag) const;
    void writeMeta(int z, int x, int y, qint64 expiry, const QByteArray &etag);
    void startFetch(const Want &w);
    void renderOffline(int z, int x, int y, int priority);
    void setStatus(const QString &text);
    static bool parseKey(const QString &key, int *z, int *x, int *y);

    TileFetcher *m_fetcher;
    OfflineTiles *m_offline;
    bool m_havePacks;
    QString m_offlineStamp;
    qint64 m_netFailedAt;    // ms epoch of the last network failure, 0 = the network works
    QSet<QString> m_inflight;
    QHash<QString, qint64> m_failedAt;       // ms epoch of the last failure, for backoff
    QString m_cacheRoot;     // current style's folder
    QString m_baseRoot;      // <data>/tiles
    QString m_source;
    QString m_customUrl;
    QString m_customAttribution;
    QString m_style;
    QString m_status;
};

#endif /* TILESTORE_HPP_ */
