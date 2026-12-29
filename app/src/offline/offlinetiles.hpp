#ifndef OFFLINETILES_HPP_
#define OFFLINETILES_HPP_

#include <QByteArray>
#include <QList>
#include <QMutex>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QThread>
#include <QWaitCondition>

// Deletes a cache folder with everything in it.
void removeCacheTree(const QString &path);

struct RenderJob
{
    QString key;            // handed back with the result
    int z, x, y;
    bool night;
    bool onlyDetailed;      // no stretched coarse data
    QString file;           // PNG to write, empty = the image comes back in memory
    int priority;           // lower is more urgent
};

// Draws tiles of the downloaded map on a low priority thread, so that the map
// stays smooth while it works.
class OfflineTiles : public QThread
{
    Q_OBJECT
public:
    explicit OfflineTiles(const QString &fontDir, QObject *parent = 0);
    virtual ~OfflineTiles();

    // Map packs to draw from; cacheRoot/offline-* folders other than keepId are stale.
    void setPacks(const QStringList &paths, const QString &cacheRoot, const QString &keepId);
    void enqueue(const RenderJob &job);
    void setWanted(const QSet<QString> &keys);      // queued jobs not in here are dropped

signals:
    // file or png holds the tile; both empty = nothing there (or it couldn't be stored).
    void rendered(const QString &key, const QString &file, const QByteArray &png);

protected:
    virtual void run();

private:
    QString m_fontDir;
    QMutex m_mutex;
    QWaitCondition m_cond;
    QList<RenderJob> m_queue;
    QStringList m_paths;
    QString m_cacheRoot, m_keepId;
    bool m_reload, m_stopping;
};

#endif /* OFFLINETILES_HPP_ */
