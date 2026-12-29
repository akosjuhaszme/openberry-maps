#include "offlinemaps.hpp"
#include "tlsnetworkaccessmanager.hpp"
#include "bbportlog.hpp"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>
#include <QUrl>
#include <QVariant>

#include <bb/data/JsonDataAccess>

#include "mbedtls/sha256.h"

#include <sys/statvfs.h>

namespace {

const char kManifestUrl[] = "https://github.com/akosjuhaszme/openberry-maps/releases/download/map-data/maps.json";
const char kUrlPrefix[] = "https://github.com/akosjuhaszme/openberry-maps/releases/download/";
// Shared storage: a pack copied here from a computer works too, and survives reinstalling.
const char kDir[] = "/accounts/1000/shared/documents/OpenBerryMaps/maps";
const qint64 kChunk = 4 * 1024 * 1024;
const qint64 kSpare = 100LL * 1024 * 1024;      // storage left free for the phone
const int kMaxFailures = 8;

QNetworkRequest requestFor(const QString &url)
{
    QNetworkRequest r((QUrl(url)));
    r.setRawHeader("User-Agent", "OpenBerry Maps (BlackBerry 10)");
    return r;
}

int statusOf(QNetworkReply *r) { return r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(); }

qint64 freeBytes(const QString &dir)
{
    struct statvfs s;
    if (statvfs(QFile::encodeName(dir).constData(), &s) != 0) return -1;
    return qint64(s.f_bavail) * qint64(s.f_frsize);
}

QString megabytes(qint64 b) { return QString("%1 MB").arg(qRound(b / 1e6)); }

QString prettyDate(const QString &yyyymmdd)
{
    const QDate d = QDate::fromString(yyyymmdd, "yyyyMMdd");
    return d.isValid() ? d.toString("yyyy-MM-dd") : yyyymmdd;
}

} // namespace

void FileCheck::run()
{
    QFile f(m_path);
    if (!f.open(QIODevice::ReadOnly)) return;
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    mbedtls_sha256_starts(&ctx, 0);
    QByteArray block;
    while (!m_stop && !(block = f.read(256 * 1024)).isEmpty())
        mbedtls_sha256_update(&ctx, reinterpret_cast<const unsigned char *>(block.constData()), size_t(block.size()));
    unsigned char sum[32];
    mbedtls_sha256_finish(&ctx, sum);
    mbedtls_sha256_free(&ctx);
    m_ok = !m_stop && f.atEnd()
            && QByteArray(reinterpret_cast<const char *>(sum), 32).toHex() == m_expected.toLatin1().toLower();
}

OfflineMaps::OfflineMaps(QObject *parent) :
    QObject(parent), m_nam(new TlsNetworkAccessManager(this)), m_check(0), m_state(Idle), m_failures(0),
    m_size(0), m_done(0)
{
    m_retry.setSingleShot(true);
    connect(&m_retry, SIGNAL(timeout()), this, SLOT(nextChunk()));
    QSettings s;
    m_installedSha = s.value("offline/sha").toString();
    m_installedDate = s.value("offline/date").toString();
    scan();
}

OfflineMaps::~OfflineMaps()
{
    if (m_check) {
        m_check->stop();
        m_check->wait();
    }
}

void OfflineMaps::scan()
{
    m_packs.clear();
    foreach (const QFileInfo &fi, QDir(kDir).entryInfoList(QStringList() << "*.pmtiles", QDir::Files, QDir::Name))
        m_packs << fi.absoluteFilePath();
    if (m_packs.isEmpty()) { m_installedSha.clear(); m_installedDate.clear(); }
}

QString OfflineMaps::stamp() const
{
    uint h = 0;
    foreach (const QString &p, m_packs) {
        const QFileInfo fi(p);
        h = h * 31 + qHash(QString("%1 %2 %3").arg(p).arg(fi.size()).arg(fi.lastModified().toTime_t()));
    }
    return QString::number(h, 16);
}

QString OfflineMaps::partPath() const { return QString("%1/%2.part").arg(kDir).arg(m_file); }

bool OfflineMaps::partial() const
{
    return canDownload() && QSettings().value("offline/partSha").toString() == m_sha && QFileInfo(partPath()).size() > 0;
}

int OfflineMaps::percent() const { return m_size > 0 ? int(m_done * 100 / m_size) : 0; }

QString OfflineMaps::downloadSize() const { return m_size > 0 ? megabytes(m_size) : QString(); }

QString OfflineMaps::status() const
{
    if (m_state == Checking) return tr("Checking the downloaded map…");
    if (m_state == Loading) {
        const QString p = tr("Downloading: %1% of %2").arg(percent()).arg(downloadSize());
        return m_message.isEmpty() ? p : p + "\n" + m_message;
    }
    if (!m_message.isEmpty()) return m_message;
    if (!installed()) return tr("No map downloaded yet.");
    if (m_installedDate.isEmpty()) return tr("A map is on the phone.");
    if (canDownload()) return tr("Map of %1 on the phone. A newer one is available (%2).")
            .arg(prettyDate(m_installedDate)).arg(prettyDate(m_date));
    return tr("Map of %1 on the phone.").arg(prettyDate(m_installedDate));
}

void OfflineMaps::setMessage(const QString &text)
{
    m_message = text;
    if (!text.isEmpty()) bbportLog("[offline] " + text);
    emit changed();
}

void OfflineMaps::refresh()
{
    if (busy() || m_manifest) return;
    scan();
    m_message.clear();
    emit changed();
    m_manifest = m_nam->get(requestFor(kManifestUrl));
    connect(m_manifest, SIGNAL(finished()), this, SLOT(onManifest()));
}

void OfflineMaps::onManifest()
{
    QNetworkReply *r = m_manifest;
    if (!r) return;
    m_manifest = 0;
    r->deleteLater();
    if (busy()) return;
    if (r->error() != QNetworkReply::NoError || statusOf(r) != 200) {
        bbportLog(QString("[offline] map list: HTTP %1 %2").arg(statusOf(r)).arg(r->errorString()));
        // Not worth a complaint when a map is already there.
        if (!installed()) setMessage(tr("The list of maps can't be loaded. Check your connection."));
        return;
    }
    bb::data::JsonDataAccess json;
    const QVariantMap root = json.loadFromBuffer(r->readAll()).toMap();
    const QVariantMap map = root.value("maps").toList().value(0).toMap();
    const QString file = map.value("file").toString(), url = map.value("url").toString();
    const QString sha = map.value("sha256").toString();
    const qint64 size = map.value("size").toLongLong();
    if (root.value("format").toInt() != 1 || size <= 0 || sha.size() != 64 || !url.startsWith(kUrlPrefix)
            || !file.endsWith(".pmtiles") || file.contains('/')) {
        if (!installed()) setMessage(tr("The list of maps can't be read. Update the app."));
        return;
    }
    m_file = file;
    m_url = url;
    m_sha = sha;
    m_size = size;
    m_date = root.value("date").toString();
    emit changed();
}

void OfflineMaps::download()
{
    if (!canDownload()) return;
    if (!QDir().mkpath(kDir)) { setMessage(tr("The map can't be saved on this phone.")); return; }
    QSettings s;
    if (s.value("offline/partSha").toString() != m_sha) {
        QFile::remove(partPath());      // left from an older map
        s.setValue("offline/partSha", m_sha);
    }
    m_done = QFileInfo(partPath()).size();
    if (m_done > m_size) { QFile::remove(partPath()); m_done = 0; }
    const qint64 room = freeBytes(kDir);
    if (room >= 0 && room < m_size - m_done + kSpare) {
        setMessage(tr("Not enough free storage: %1 is needed.").arg(megabytes(m_size - m_done + kSpare)));
        return;
    }
    bbportLog(QString("[offline] download of %1 from %2 / %3 bytes").arg(m_file).arg(m_done).arg(m_size));
    m_state = Loading;
    m_failures = 0;
    setMessage(QString());
    nextChunk();
}

void OfflineMaps::nextChunk()
{
    if (m_state != Loading || m_chunk) return;
    if (m_done >= m_size) {
        m_state = Checking;
        m_check = new FileCheck(partPath(), m_sha, this);
        connect(m_check, SIGNAL(finished()), this, SLOT(onChecked()));
        m_check->start(QThread::LowPriority);
        emit changed();
        return;
    }
    QNetworkRequest r = requestFor(m_url);
    r.setRawHeader("Range", "bytes=" + QByteArray::number(m_done) + "-" + QByteArray::number(qMin(m_done + kChunk, m_size) - 1));
    m_chunk = m_nam->get(r);
    connect(m_chunk, SIGNAL(finished()), this, SLOT(onChunk()));
}

void OfflineMaps::onChunk()
{
    QNetworkReply *r = m_chunk;
    if (!r) return;
    m_chunk = 0;
    r->deleteLater();
    if (m_state != Loading) return;
    const QByteArray data = r->readAll();
    if (r->error() != QNetworkReply::NoError || statusOf(r) != 206 || data.size() != qMin(kChunk, m_size - m_done)) {
        chunkFailed(QString("HTTP %1, %2 bytes, %3").arg(statusOf(r)).arg(data.size()).arg(r->errorString()));
        return;
    }
    QFile f(partPath());
    if (!f.open(QIODevice::ReadWrite) || !f.resize(m_done) || !f.seek(m_done) || f.write(data) != data.size() || !f.flush()) {
        m_state = Idle;
        setMessage(tr("The map can't be saved: %1").arg(f.errorString()));
        return;
    }
    f.close();
    m_done += data.size();
    m_failures = 0;
    m_message.clear();
    emit changed();
    nextChunk();
}

void OfflineMaps::chunkFailed(const QString &why)
{
    bbportLog(QString("[offline] piece at %1 failed: %2").arg(m_done).arg(why));
    if (++m_failures > kMaxFailures) {
        m_state = Idle;
        setMessage(tr("The download stopped at %1%. It can continue from there.").arg(percent()));
        return;
    }
    setMessage(tr("No connection, trying again…"));
    m_retry.start(qMin(60, 2 << m_failures) * 1000);
}

void OfflineMaps::cancel()
{
    if (m_state != Loading) return;
    m_state = Idle;
    m_retry.stop();
    if (m_chunk) {
        QNetworkReply *r = m_chunk;
        m_chunk = 0;
        r->disconnect(this);
        connect(r, SIGNAL(finished()), r, SLOT(deleteLater()));
        r->abort();
    }
    setMessage(QString());
}

void OfflineMaps::onChecked()
{
    if (!m_check) return;
    const bool ok = m_check->ok();
    m_check->deleteLater();
    m_check = 0;
    m_state = Idle;
    QSettings s;
    s.remove("offline/partSha");
    const QString target = QString("%1/%2").arg(kDir).arg(m_file);
    if (!ok) {
        QFile::remove(partPath());
        m_done = 0;
        setMessage(tr("The downloaded map is damaged. Please download it again."));
        return;
    }
    QFile::remove(target);
    if (!QFile::rename(partPath(), target)) {
        setMessage(tr("The map can't be saved on this phone."));
        return;
    }
    m_installedSha = m_sha;
    m_installedDate = m_date;
    s.setValue("offline/sha", m_sha);
    s.setValue("offline/date", m_date);
    scan();
    bbportLog("[offline] map installed: " + target);
    setMessage(QString());
    emit packsChanged();
}

void OfflineMaps::remove()
{
    if (busy()) return;
    foreach (const QString &p, m_packs) QFile::remove(p);
    if (!m_file.isEmpty()) QFile::remove(partPath());
    QSettings s;
    s.remove("offline/sha");
    s.remove("offline/date");
    s.remove("offline/partSha");
    m_installedSha.clear();
    m_installedDate.clear();
    m_done = 0;
    scan();
    setMessage(QString());
    emit packsChanged();
}
