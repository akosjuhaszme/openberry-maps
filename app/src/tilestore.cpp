#include "tilestore.hpp"
#include "tilefetcher.hpp"
#include "offlinetiles.hpp"
#include "bbportlog.hpp"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QCryptographicHash>
#include <QList>
#include <QSettings>
#include <QThread>
#include <QUrl>
#include <QtAlgorithms>

namespace {

const int kConnections = 3;
const qint64 kCacheMaxBytes = 200LL * 1024 * 1024;
const qint64 kCacheTrimTo = 160LL * 1024 * 1024;
const qint64 kRetryAfterFailureMs = 5000;
// After a network failure the downloaded map is drawn at once for this long,
// instead of waiting for every tile to fail.
const qint64 kNetDownMs = 20000;
const qint64 kDefaultMaxAgeSecs = 7 * 86400;   // if a response ever lacks max-age

qint64 nowSecs() { return QDateTime::currentDateTime().toTime_t(); }
qint64 nowMs() { return QDateTime::currentMSecsSinceEpoch(); }

// Off the UI thread at startup: trims the cache to kCacheTrimTo when it exceeds
// kCacheMaxBytes (oldest first), and deletes the Google tiles cached by
// BerryMaps <= 0.1.0.5 (Google's terms don't allow keeping them once unused).
class CacheMaintenance : public QThread
{
public:
    CacheMaintenance(const QString &root, const QStringList &obsolete) : m_root(root), m_obsolete(obsolete) {}
protected:
    virtual void run()
    {
        foreach (const QString &dir, m_obsolete) {
            if (!QDir(dir).exists()) continue;
            removeCacheTree(dir);
            bbportLog("[cache] eliminata cache obsoleta " + QDir(dir).dirName());
        }
        QList<QPair<qint64, QString> > files;  // (mtime, path)
        QHash<QString, qint64> sizes;
        qint64 total = 0;
        QDirIterator it(m_root, QStringList() << "*.png", QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            QString p = it.next();
            QFileInfo fi(p);
            total += fi.size();
            sizes.insert(p, fi.size());
            files << qMakePair(qint64(fi.lastModified().toTime_t()), p);
        }
        bbportLog(QString("[cache] %1 tessere, %2 MB").arg(files.size()).arg(total / 1048576.0, 0, 'f', 1));
        if (total <= kCacheMaxBytes) return;
        qSort(files);
        for (int i = 0; i < files.size() && total > kCacheTrimTo; ++i) {
            QString p = files.at(i).second;
            QFile::remove(p);
            QFile::remove(p.left(p.size() - 4) + ".meta");
            total -= sizes.value(p);
        }
        bbportLog(QString("[cache] ridotta a %1 MB").arg(total / 1048576.0, 0, 'f', 1));
    }
private:
    QString m_root;
    QStringList m_obsolete;
};

} // namespace

TileStore::TileStore(QObject *parent) :
    QObject(parent), m_fetcher(0), m_offline(0), m_havePacks(false), m_netFailedAt(0), m_source("osm"), m_style("voyager")
{
    m_fetcher = new TileFetcher(QByteArray(), kConnections, this);
    connect(m_fetcher, SIGNAL(finished(QString,int,QByteArray,QByteArray,int,QString)),
            this, SLOT(onFetched(QString,int,QByteArray,QByteArray,int,QString)));

    m_offline = new OfflineTiles(QDir::currentPath() + "/app/native/assets/fonts", this);
    connect(m_offline, SIGNAL(rendered(QString,QString,QByteArray)), this, SLOT(onRendered(QString,QString,QByteArray)));

    m_baseRoot = QDir::homePath() + "/openberrymaps_tiles";
    QSettings s;
    m_source = s.value("map/tileSource", "osm").toString();
    if (m_source != "osm" && m_source != "carto-voyager"
            && m_source != "carto-dark-matter" && m_source != "custom"
            && m_source != "offline")
        m_source = "osm";
    m_customUrl = s.value("map/customTileUrl").toString();
    m_customAttribution = s.value("map/customTileAttribution").toString();
    updateCacheRoot();
    QDir().mkpath(m_cacheRoot);
    CacheMaintenance *maint = new CacheMaintenance(m_baseRoot, QStringList()
            << QDir::homePath() + "/openberrymaps_tiles/roadmap"    // Google tiles (<= 0.1.0.5)
            << QDir::homePath() + "/openberrymaps_tiles/carto/dark" // old style-specific CARTO cache
            << QDir::homePath() + "/openberrymaps_tiles/carto/night"
            << QDir::homePath() + "/openberrymaps_tiles/carto/night2");
    connect(maint, SIGNAL(finished()), maint, SLOT(deleteLater()));
    maint->start(QThread::LowPriority);

    // Leftovers of the Google tile source and the removed CARTO request counter.
    s.remove("tiles");
    s.remove("quota/day");
    s.remove("quota/count");
    s.remove("quota/carto");
    s.remove("map/source");
}

TileStore::~TileStore()
{
    delete m_fetcher;  // stops and joins the worker threads first
    m_fetcher = 0;
    delete m_offline;
    m_offline = 0;
}

QString TileStore::key(int z, int x, int y)
{
    return QString("%1/%2/%3").arg(z).arg(x).arg(y);
}

bool TileStore::parseKey(const QString &key, int *z, int *x, int *y)
{
    QStringList p = key.split('/');
    if (p.size() != 3) return false;
    *z = p.at(0).toInt();
    *x = p.at(1).toInt();
    *y = p.at(2).toInt();
    return true;
}

QString TileStore::cacheId() const
{
    if (m_source == "offline") return "offline-" + m_offlineStamp;
    if (m_source != "custom") return m_source;
    QByteArray hash = QCryptographicHash::hash(m_customUrl.toUtf8(), QCryptographicHash::Md5).toHex();
    return "custom-" + QString::fromLatin1(hash);
}

QString TileStore::requestStyle() const
{
    if (m_source == "carto-dark-matter") return "dark_all";
    if (m_source == "carto-voyager" || m_source == "offline") return m_style;
    return "standard";
}

QString TileStore::rootFor(const QString &sourceId, const QString &style) const
{
    QString root = m_baseRoot + "/" + sourceId;
    if ((sourceId == "carto-voyager" || sourceId.startsWith("offline")) && style == "dark_all") root += "/night3";
    return root;
}

QString TileStore::urlTemplate() const
{
    if (m_source == "osm")
        return "https://tile.openstreetmap.org/{z}/{x}/{y}.png";
    if (m_source == "carto-voyager") {
        if (requestStyle() == "dark_all")
            return "https://basemaps.cartocdn.com/rastertiles/dark_all/{z}/{x}/{y}@2x.png";
        return "https://basemaps.cartocdn.com/rastertiles/voyager/{z}/{x}/{y}@2x.png";
    }
    if (m_source == "carto-dark-matter")
        return "https://basemaps.cartocdn.com/rastertiles/dark_all/{z}/{x}/{y}@2x.png";
    return m_customUrl;
}

QString TileStore::jobKey(const QString &tileKey, const QString &sourceId, const QString &style) const
{
    return sourceId + "|" + style + "|" + tileKey;
}

void TileStore::updateCacheRoot()
{
    m_cacheRoot = rootFor(cacheId(), requestStyle());
}

void TileStore::persistSource()
{
    QSettings s;
    s.setValue("map/tileSource", m_source);
    s.setValue("map/customTileUrl", m_customUrl);
    s.setValue("map/customTileAttribution", m_customAttribution);
}

QString TileStore::attribution() const
{
    if (m_source == "osm" || m_source == "offline") return QString::fromUtf8("© OpenStreetMap contributors");
    if (m_source == "custom") return m_customAttribution;
    return QString::fromUtf8("© OpenStreetMap contributors, © CARTO");
}

void TileStore::setTileSource(const QString &source)
{
    if (source != "osm" && source != "carto-voyager"
            && source != "carto-dark-matter" && source != "custom"
            && source != "offline")
        return;
    if (source == m_source) return;
    m_source = source;
    persistSource();
    updateCacheRoot();
    QDir().mkpath(m_cacheRoot);
    m_inflight.clear();
    m_failedAt.clear();
    setStatus(QString());
    emit sourceChanged();
}

void TileStore::setCustomTileSource(const QString &url, const QString &attributionText)
{
    if (m_customUrl == url && m_customAttribution == attributionText && m_source == "custom") return;
    m_customUrl = url.trimmed();
    m_customAttribution = attributionText.trimmed();
    m_source = "custom";
    persistSource();
    updateCacheRoot();
    QDir().mkpath(m_cacheRoot);
    m_inflight.clear();
    m_failedAt.clear();
    setStatus(QString());
    emit sourceChanged();
}

void TileStore::setStyle(const QString &style)
{
    if (style == m_style) return;
    m_style = style;
    updateCacheRoot();
    QDir().mkpath(m_cacheRoot);
    // Requests of the other style still in flight are kept for its cache but
    // never shown (see onFetched); their keys must not block this style's.
    m_inflight.clear();
    m_failedAt.clear();
}

QString TileStore::tilePath(int z, int x, int y) const
{
    return QString("%1/%2/%3/%4.png").arg(m_cacheRoot).arg(z).arg(x).arg(y);
}

bool TileStore::readMeta(int z, int x, int y, qint64 *expiry, QByteArray *etag) const
{
    QString p = tilePath(z, x, y);
    QFile f(p.left(p.size() - 4) + ".meta");
    if (!f.open(QIODevice::ReadOnly)) return false;
    QList<QByteArray> parts = f.readAll().trimmed().split(' ');
    *expiry = parts.value(0).toLongLong();
    *etag = parts.value(1);
    return true;
}

void TileStore::writeMeta(int z, int x, int y, qint64 expiry, const QByteArray &etag)
{
    QString p = tilePath(z, x, y);
    QFile f(p.left(p.size() - 4) + ".meta");
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        f.write(QByteArray::number(expiry) + " " + etag);
}

QString TileStore::freshTileUrl(int z, int x, int y) const
{
    qint64 expiry = 0;
    QByteArray etag;
    if (!readMeta(z, x, y, &expiry, &etag) || expiry <= nowSecs()) return QString();
    QString p = tilePath(z, x, y);
    if (!QFile::exists(p)) return QString();
    return QUrl::fromLocalFile(p).toString();
}

QString TileStore::cachedTileUrl(int z, int x, int y) const
{
    QString p = tilePath(z, x, y);
    if (!QFile::exists(p)) return QString();
    return QUrl::fromLocalFile(p).toString();
}

void TileStore::setStatus(const QString &text)
{
    if (text == m_status) return;
    m_status = text;
    if (!text.isEmpty()) bbportLog("[store] " + text);
    emit statusChanged(text);
}

void TileStore::request(int z, int x, int y, int priority)
{
    if (m_source == "custom" && m_customAttribution.isEmpty()) {
        setStatus(tr("Enter attribution for the custom source"));
        return;
    }
    QString k = key(z, x, y);
    QString id = cacheId();
    QString style = requestStyle();
    QString requestKey = jobKey(k, id, style);
    if (m_inflight.contains(requestKey)) return;
    if (nowMs() - m_failedAt.value(requestKey, 0) < kRetryAfterFailureMs) return;
    QString fresh = freshTileUrl(z, x, y);
    if (!fresh.isEmpty()) {
        emit tileReady(k, fresh, QByteArray());
        return;
    }
    if (m_source == "offline") {
        if (m_havePacks) renderOffline(z, x, y, priority);
        else setStatus(tr("No map downloaded yet: Settings, Downloaded map"));
        return;
    }
    if (m_havePacks && nowMs() - m_netFailedAt < kNetDownMs && cachedTileUrl(z, x, y).isEmpty()) {
        renderOffline(z, x, y, priority);
        return;
    }
    Want w = { z, x, y, priority };
    startFetch(w);
}

void TileStore::startFetch(const Want &w)
{
    QString k = key(w.z, w.x, w.y);
    QString id = cacheId();
    QString style = requestStyle();
    QString templ = urlTemplate();
    if (m_source == "custom" && m_customAttribution.isEmpty()) {
        setStatus(tr("Enter attribution for the custom source"));
        return;
    }
    QString url = templ;
    url.replace("{z}", QString::number(w.z));
    url.replace("{x}", QString::number(w.x));
    url.replace("{y}", QString::number(w.y));
    QUrl parsed(url);
    if (!parsed.isValid() || parsed.scheme() != "https" || parsed.host().isEmpty()
            || parsed.port(-1) != -1) {
        setStatus(tr("Invalid tile URL: an HTTPS template with {z}, {x}, and {y} is required"));
        return;
    }
    if (m_source == "custom" && (templ.indexOf("{z}") < 0 || templ.indexOf("{x}") < 0
                                 || templ.indexOf("{y}") < 0)) {
        setStatus(tr("Invalid tile URL: the {z}, {x}, and {y} placeholders are required"));
        return;
    }
    qint64 expiry = 0;
    QByteArray etag;
    bool haveFile = QFile::exists(tilePath(w.z, w.x, w.y)) && readMeta(w.z, w.x, w.y, &expiry, &etag);
    TileJob job;
    job.key = jobKey(k, id, style);
    job.host = parsed.host().toUtf8();
    job.path = parsed.encodedPath();
    if (job.path.isEmpty()) job.path = "/";
    if (!parsed.encodedQuery().isEmpty()) job.path += "?" + parsed.encodedQuery();
    job.etag = haveFile ? etag : QByteArray();   // expired copy on disk -> revalidate
    job.priority = w.priority;
    job.composeNight = style == "dark_all"
            && (m_source == "carto-voyager" || m_source == "carto-dark-matter");
    m_inflight.insert(job.key);
    m_fetcher->enqueue(job);
}

void TileStore::setWanted(const QSet<QString> &keys)
{
    QSet<QString> jobKeys;
    QString id = cacheId();
    QString style = requestStyle();
    foreach (const QString &k, keys) jobKeys.insert(jobKey(k, id, style));
    m_fetcher->setWanted(jobKeys);
    m_offline->setWanted(jobKeys);
    // Jobs dropped from the fetcher queue would otherwise stay "in flight"
    // forever and never be asked again when scrolled back into view.
    QList<QString> stale;
    foreach (const QString &k, m_inflight)
        if (!jobKeys.contains(k)) stale << k;
    foreach (const QString &k, stale) m_inflight.remove(k);
}

void TileStore::onFetched(const QString &jobKey, int status, const QByteArray &body,
                          const QByteArray &etag, int maxAge, const QString &error)
{
    QStringList parts = jobKey.split('|');
    if (parts.size() != 3) return;
    const QString sourceId = parts.at(0);
    const QString style = parts.at(1);
    const QString k = parts.at(2);
    int z, x, y;
    if (!parseKey(k, &z, &x, &y)) return;
    const bool current = sourceId == cacheId() && style == requestStyle();
    if (!current) {
        // Arrived after a source/style switch: cache it for later, don't show it.
        QString p = QString("%1/%2/%3/%4.png").arg(rootFor(sourceId, style)).arg(z).arg(x).arg(y);
        if (maxAge == -2) {
            QFile::remove(p);
            QFile::remove(p.left(p.size() - 4) + ".meta");
        } else if (status == 200 && !body.isEmpty()) {
            QDir().mkpath(QFileInfo(p).absolutePath());
            QFile f(p);
            if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) f.write(body);
            QFile m(p.left(p.size() - 4) + ".meta");
            if (m.open(QIODevice::WriteOnly | QIODevice::Truncate))
                m.write(QByteArray::number(nowSecs() + (maxAge >= 0 ? maxAge : kDefaultMaxAgeSecs)) + " " + etag);
        }
        return;
    }
    m_inflight.remove(jobKey);
    m_netFailedAt = status == 0 ? nowMs() : 0;
    const qint64 expiry = nowSecs() + (maxAge >= 0 ? maxAge : kDefaultMaxAgeSecs);

    if (status == 200 && !body.isEmpty()) {
        QString p = tilePath(z, x, y);
        if (maxAge == -2) {
            QFile::remove(p);
            QFile::remove(p.left(p.size() - 4) + ".meta");
            setStatus(QString());
            emit tileReady(k, QString(), body);
            return;
        }
        QDir().mkpath(QFileInfo(p).absolutePath());
        QFile tmp(p + ".tmp");
        if (tmp.open(QIODevice::WriteOnly | QIODevice::Truncate) && tmp.write(body) == body.size()) {
            tmp.close();
            QFile::remove(p);
            tmp.rename(p);
            writeMeta(z, x, y, expiry, etag);
            setStatus(QString());
            emit tileReady(k, QUrl::fromLocalFile(p).toString(), QByteArray());
        } else {
            // Phone storage full: the tile can still be shown.
            tmp.close();
            tmp.remove();
            setStatus(QString());
            emit tileReady(k, QString(), body);
        }
        return;
    }
    if (status == 304) {
        setStatus(QString());
        if (maxAge == -2) {
            QString p = tilePath(z, x, y);
            QFile f(p);
            QByteArray body;
            if (f.open(QIODevice::ReadOnly)) body = f.readAll();
            QFile::remove(p);
            QFile::remove(p.left(p.size() - 4) + ".meta");
            if (!body.isEmpty()) emit tileReady(k, QString(), body);
            return;
        }
        qint64 oldExpiry = 0;
        QByteArray oldEtag;
        readMeta(z, x, y, &oldExpiry, &oldEtag);
        writeMeta(z, x, y, expiry, etag.isEmpty() ? oldEtag : etag);
        emit tileReady(k, QUrl::fromLocalFile(tilePath(z, x, y)).toString(), QByteArray());
        return;
    }
    if (status == 0 && m_havePacks && cachedTileUrl(z, x, y).isEmpty()) {
        bbportLog("[store] no network, using the downloaded map: " + error);
        renderOffline(z, x, y, 0);
        return;
    }
    m_failedAt.insert(jobKey, nowMs());
    setStatus(status == 0 ? tr("Network unavailable: %1").arg(error)
                          : tr("Tile HTTP error %1").arg(status));
    if (status == 0 || status == 429 || status >= 500) emit retryNeeded();
}

// ------------------------------------------------------------------ downloaded map

void TileStore::setOfflinePacks(const QStringList &paths, const QString &stamp)
{
    if (stamp == m_offlineStamp && m_havePacks == !paths.isEmpty()) return;
    m_havePacks = !paths.isEmpty();
    m_offlineStamp = stamp;
    updateCacheRoot();
    m_offline->setPacks(paths, m_baseRoot, "offline-" + stamp);
    if (m_source != "offline") return;
    QDir().mkpath(m_cacheRoot);
    m_inflight.clear();
    m_failedAt.clear();
    setStatus(QString());
    emit sourceChanged();
}

void TileStore::renderOffline(int z, int x, int y, int priority)
{
    const bool chosen = m_source == "offline";
    RenderJob job;
    job.key = jobKey(key(z, x, y), cacheId(), requestStyle());
    job.z = z;
    job.x = x;
    job.y = y;
    job.night = m_style == "dark_all" || m_source == "carto-dark-matter";
    // Standing in for an online map: only where the pack is as detailed as that.
    job.onlyDetailed = !chosen;
    if (chosen) job.file = tilePath(z, x, y);   // never into the cache of another source
    job.priority = priority;
    m_inflight.insert(job.key);
    m_offline->enqueue(job);
}

void TileStore::onRendered(const QString &jobKey, const QString &file, const QByteArray &png)
{
    const QStringList parts = jobKey.split('|');
    if (parts.size() != 3 || parts.at(0) != cacheId() || parts.at(1) != requestStyle()) return;
    m_inflight.remove(jobKey);
    if (!file.isEmpty() || !png.isEmpty()) {
        setStatus(QString());
        emit tileReady(parts.at(2), file.isEmpty() ? QString() : QUrl::fromLocalFile(file).toString(), png);
        return;
    }
    m_failedAt.insert(jobKey, nowMs());
    if (m_source == "offline") return;          // the pack has nothing here
    setStatus(tr("Network unavailable: %1").arg(tr("not on the downloaded map")));
    emit retryNeeded();
}
