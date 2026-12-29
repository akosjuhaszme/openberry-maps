#include "offlinetiles.hpp"
#include "tilerenderer.hpp"
#include "bbportlog.hpp"

#include <QBuffer>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QMutexLocker>
#include <QtGui/QImage>

namespace {
const int kPngQuality = 80;         // fast, weak compression: the file is only a cache
const qint64 kFreshSecs = 10LL * 365 * 86400;   // valid until the pack changes
const int kLogEvery = 50;
}

void removeCacheTree(const QString &path)
{
    QDirIterator it(path, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) QFile::remove(it.next());
    QDirIterator dirs(path, QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    QStringList all;
    while (dirs.hasNext()) all << dirs.next();
    for (int i = all.size() - 1; i >= 0; --i) QDir().rmdir(all.at(i));
    QDir().rmdir(path);
}

OfflineTiles::OfflineTiles(const QString &fontDir, QObject *parent) :
    QThread(parent), m_fontDir(fontDir), m_reload(false), m_stopping(false)
{
}

OfflineTiles::~OfflineTiles()
{
    {
        QMutexLocker lock(&m_mutex);
        m_stopping = true;
        m_queue.clear();
        m_cond.wakeAll();
    }
    wait();
}

void OfflineTiles::setPacks(const QStringList &paths, const QString &cacheRoot, const QString &keepId)
{
    QMutexLocker lock(&m_mutex);
    m_paths = paths;
    m_cacheRoot = cacheRoot;
    m_keepId = keepId;
    m_reload = true;
    m_queue.clear();
    m_cond.wakeOne();
    if (!isRunning()) start(QThread::LowPriority);
}

void OfflineTiles::enqueue(const RenderJob &job)
{
    QMutexLocker lock(&m_mutex);
    for (int i = 0; i < m_queue.size(); ++i)
        if (m_queue.at(i).key == job.key) { m_queue[i] = job; return; }
    m_queue.append(job);
    m_cond.wakeOne();
}

void OfflineTiles::setWanted(const QSet<QString> &keys)
{
    QMutexLocker lock(&m_mutex);
    for (int i = m_queue.size() - 1; i >= 0; --i)
        if (!keys.contains(m_queue.at(i).key)) m_queue.removeAt(i);
}

void OfflineTiles::run()
{
    TileRenderer renderer;
    if (!renderer.loadFonts(m_fontDir)) bbportLog("[offline] map fonts missing in " + m_fontDir);
    int drawn = 0;
    qint64 spentMs = 0;
    for (;;) {
        RenderJob job;
        bool reload = false, haveJob = false;
        QStringList paths;
        QString cacheRoot, keepId;
        {
            QMutexLocker lock(&m_mutex);
            while (!m_stopping && !m_reload && m_queue.isEmpty()) m_cond.wait(&m_mutex);
            if (m_stopping) return;
            if (m_reload) {
                m_reload = false;
                reload = true;
                paths = m_paths;
                cacheRoot = m_cacheRoot;
                keepId = m_keepId;
            } else {
                int best = 0;
                for (int i = 1; i < m_queue.size(); ++i)
                    if (m_queue.at(i).priority < m_queue.at(best).priority) best = i;
                job = m_queue.takeAt(best);
                haveJob = true;
            }
        }
        if (reload) {
            renderer.setPacks(paths);
            bbportLog(QString("[offline] %1 map pack(s), usable: %2").arg(paths.size()).arg(renderer.hasPacks() ? "yes" : "no"));
            foreach (const QString &dir, QDir(cacheRoot).entryList(QStringList() << "offline-*", QDir::Dirs))
                if (dir != keepId) removeCacheTree(cacheRoot + "/" + dir);
        }
        if (!haveJob) continue;

        QElapsedTimer timer;
        timer.start();
        const QImage img = renderer.render(job.z, job.x, job.y, job.night, job.onlyDetailed);
        QString file;
        QByteArray png;
        if (!img.isNull()) {
            QBuffer buf(&png);
            buf.open(QIODevice::WriteOnly);
            img.save(&buf, "PNG", kPngQuality);
            buf.close();
            if (!job.file.isEmpty()) {
                QDir().mkpath(QFileInfo(job.file).absolutePath());
                QFile tmp(job.file + ".tmp");
                QFile meta(job.file.left(job.file.size() - 4) + ".meta");   // see TileStore::readMeta
                if (tmp.open(QIODevice::WriteOnly | QIODevice::Truncate) && tmp.write(png) == png.size() && tmp.flush()
                        && meta.open(QIODevice::WriteOnly | QIODevice::Truncate)
                        && meta.write(QByteArray::number(qint64(QDateTime::currentDateTime().toTime_t()) + kFreshSecs) + " ") > 0) {
                    tmp.close();
                    QFile::remove(job.file);
                    if (tmp.rename(job.file)) file = job.file;
                }
                if (file.isEmpty()) tmp.remove();   // storage full: shown from memory
                else png.clear();
            }
        }
        spentMs += timer.elapsed();
        if (++drawn % kLogEvery == 0) {
            bbportLog(QString("[offline] %1 tiles drawn, last %2: %3 ms each").arg(drawn).arg(kLogEvery).arg(spentMs / kLogEvery));
            spentMs = 0;
        }
        emit rendered(job.key, file, png);
    }
}
