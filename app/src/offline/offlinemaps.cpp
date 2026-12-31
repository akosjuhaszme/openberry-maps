#include "offlinemaps.hpp"
#include "tlsnetworkaccessmanager.hpp"
#include "bbportlog.hpp"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegExp>
#include <QSettings>
#include <QUrl>
#include <QVariant>

#include <bb/data/JsonDataAccess>

#include "mbedtls/sha256.h"

#include <sys/statvfs.h>

namespace {

const char kManifestUrl[] = "https://github.com/akosjuhaszme/osm-country-packs/releases/download/packs/maps.json";
// The files may move to another repository of the project without an app update.
const char kUrlPrefix[] = "https://github.com/akosjuhaszme/";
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
    QObject(parent), m_nam(new TlsNetworkAccessManager(this)), m_check(0), m_state(Idle), m_failures(0), m_done(0)
{
    m_retry.setSingleShot(true);
    connect(&m_retry, SIGNAL(timeout()), this, SLOT(nextChunk()));
    m_country = QSettings().value("offline/country").toString();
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
}

const OfflineMaps::Offer *OfflineMaps::offer() const
{
    for (int i = 0; i < m_offers.size(); ++i)
        if (m_offers.at(i).id == m_country) return &m_offers.at(i);
    return 0;
}

QVariantList OfflineMaps::countries() const
{
    QVariantList list;
    for (int i = 0; i < m_offers.size(); ++i) {
        QVariantMap m;
        m["id"] = m_offers.at(i).id;
        m["name"] = m_offers.at(i).name;
        list << m;
    }
    return list;
}

void OfflineMaps::setCountry(const QString &id)
{
    if (busy() || id.isEmpty() || id == m_country) return;
    m_country = id;
    QSettings().setValue("offline/country", id);
    setMessage(QString());
}

QString OfflineMaps::packPath() const { return QString("%1/%2.pmtiles").arg(kDir).arg(m_country); }

QString OfflineMaps::partPath() const { return QString("%1/%2.part").arg(kDir).arg(m_country); }

bool OfflineMaps::installed() const { return !m_country.isEmpty() && m_packs.contains(packPath()); }

// "sha" or "date" of the chosen country's map on the phone; empty when it was copied there by hand.
QString OfflineMaps::installedValue(const char *what) const
{
    return installed() ? QSettings().value(QString("offline/%1/%2").arg(m_country).arg(what)).toString() : QString();
}

bool OfflineMaps::canDownload() const
{
    const Offer *o = offer();
    return m_state == Idle && o && installedValue("sha") != o->sha;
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

bool OfflineMaps::partial() const
{
    return canDownload() && QSettings().value(QString("offline/%1/part").arg(m_country)).toString() == offer()->sha
            && QFileInfo(partPath()).size() * 100 >= offer()->size;     // less than 1%: as good as nothing
}

int OfflineMaps::percent() const { return offer() ? int(m_done * 100 / offer()->size) : 0; }

QString OfflineMaps::downloadSize() const { return offer() ? megabytes(offer()->size) : QString(); }

QString OfflineMaps::status() const
{
    if (m_state == Checking) return tr("Checking the downloaded map…");
    if (m_state == Loading) {
        const QString p = tr("Downloading: %1% of %2").arg(percent()).arg(downloadSize());
        return m_message.isEmpty() ? p : p + "\n" + m_message;
    }
    if (!m_message.isEmpty()) return m_message;
    if (m_offers.isEmpty() && !any()) return m_manifest ? tr("Loading the list of maps…") : tr("No map downloaded yet.");
    if (partial()) return tr("%1 of %2 is downloaded. Tap Continue for the rest.")
            .arg(megabytes(QFileInfo(partPath()).size())).arg(downloadSize());
    if (!installed()) return tr("This map is not on the phone.");
    const QString date = installedValue("date");
    if (date.isEmpty()) return tr("This map is on the phone.");
    if (canDownload()) return tr("Map of %1 on the phone. A newer one is available (%2).")
            .arg(prettyDate(date)).arg(prettyDate(offer()->date));
    return tr("Map of %1 on the phone.").arg(prettyDate(date));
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
    m_manifest = m_nam->get(requestFor(kManifestUrl));
    connect(m_manifest, SIGNAL(finished()), this, SLOT(onManifest()));
    emit changed();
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
        if (!any()) setMessage(tr("The list of maps can't be loaded. Check your connection."));
        return;
    }
    bb::data::JsonDataAccess json;
    const QVariantMap root = json.loadFromBuffer(r->readAll()).toMap();
    const QString locale = QLocale::system().name();        // "hu_HU"
    QVector<Offer> offers;
    foreach (const QVariant &v, root.value("maps").toList()) {
        const QVariantMap map = v.toMap(), names = map.value("names").toMap();
        Offer o;
        o.id = map.value("id").toString();
        o.country = map.value("country").toString();
        o.name = names.value(locale.left(2)).toString();
        if (o.name.isEmpty()) o.name = names.value("en").toString();
        o.url = map.value("url").toString();
        o.sha = map.value("sha256").toString();
        o.date = map.value("date").toString();
        o.size = map.value("size").toLongLong();
        // The id becomes a file name.
        if (!QRegExp("[a-z0-9-]+").exactMatch(o.id) || o.name.isEmpty() || o.size <= 0 || o.sha.size() != 64
                || !o.url.startsWith(kUrlPrefix)) continue;
        offers << o;
    }
    if (root.value("format").toInt() != 1 || offers.isEmpty()) {
        if (!any()) setMessage(tr("The list of maps can't be read. Update the app."));
        return;
    }
    m_offers = offers;
    if (!offer()) {
        // First time: the country of the phone's region setting, if there is a map of it.
        m_country = offers.at(0).id;
        for (int i = 0; i < offers.size(); ++i)
            if (offers.at(i).country == locale.mid(3, 2)) m_country = offers.at(i).id;
    }
    emit countriesChanged();
    emit changed();
}

void OfflineMaps::download()
{
    if (!canDownload()) return;
    const Offer o = *offer();
    if (!QDir().mkpath(kDir)) { setMessage(tr("The map can't be saved on this phone.")); return; }
    QSettings s;
    const QString partKey = QString("offline/%1/part").arg(m_country);
    if (s.value(partKey).toString() != o.sha) {
        QFile::remove(partPath());      // left from an older map
        s.setValue(partKey, o.sha);
    }
    m_done = QFileInfo(partPath()).size();
    if (m_done > o.size) { QFile::remove(partPath()); m_done = 0; }
    const qint64 room = freeBytes(kDir), need = o.size - m_done + kSpare;
    if (room >= 0 && room < need) {
        setMessage(tr("Not enough free storage: %1 is needed.").arg(megabytes(need)));
        return;
    }
    bbportLog(QString("[offline] download of %1 from %2 / %3 bytes").arg(o.id).arg(m_done).arg(o.size));
    m_state = Loading;
    m_failures = 0;
    setMessage(QString());
    nextChunk();
}

void OfflineMaps::nextChunk()
{
    if (m_state != Loading || m_chunk || !offer()) return;
    const Offer o = *offer();
    if (m_done >= o.size) {
        m_state = Checking;
        m_check = new FileCheck(partPath(), o.sha, this);
        connect(m_check, SIGNAL(finished()), this, SLOT(onChecked()));
        m_check->start(QThread::LowPriority);
        emit changed();
        return;
    }
    QNetworkRequest r = requestFor(o.url);
    r.setRawHeader("Range", "bytes=" + QByteArray::number(m_done) + "-" + QByteArray::number(qMin(m_done + kChunk, o.size) - 1));
    m_chunk = m_nam->get(r);
    connect(m_chunk, SIGNAL(finished()), this, SLOT(onChunk()));
}

void OfflineMaps::onChunk()
{
    QNetworkReply *r = m_chunk;
    if (!r) return;
    m_chunk = 0;
    r->deleteLater();
    if (m_state != Loading || !offer()) return;
    const QByteArray data = r->readAll();
    if (r->error() != QNetworkReply::NoError || statusOf(r) != 206 || data.size() != qMin(kChunk, offer()->size - m_done)) {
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
    const bool ok = m_check->ok() && offer();
    m_check->deleteLater();
    m_check = 0;
    m_state = Idle;
    QSettings s;
    const QString group = "offline/" + m_country + "/";
    s.remove(group + "part");
    if (!ok) {
        QFile::remove(partPath());
        m_done = 0;
        setMessage(tr("The downloaded map is damaged. Please download it again."));
        return;
    }
    QFile::remove(packPath());
    if (!QFile::rename(partPath(), packPath())) {
        scan();
        setMessage(tr("The map can't be saved on this phone."));
        emit packsChanged();
        return;
    }
    s.setValue(group + "sha", offer()->sha);
    s.setValue(group + "date", offer()->date);
    scan();
    bbportLog("[offline] map installed: " + packPath());
    setMessage(QString());
    emit packsChanged();
}

void OfflineMaps::remove()
{
    if (busy() || m_country.isEmpty()) return;
    QFile::remove(packPath());
    QFile::remove(partPath());
    QSettings().remove("offline/" + m_country);
    m_done = 0;
    scan();
    setMessage(QString());
    emit packsChanged();
}
