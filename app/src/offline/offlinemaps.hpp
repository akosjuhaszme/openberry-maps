#ifndef OFFLINEMAPS_HPP_
#define OFFLINEMAPS_HPP_

#include <QFile>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QThread>
#include <QTimer>
#include <QVariantList>
#include <QVector>

class QNetworkAccessManager;
class QNetworkReply;

// SHA-256 of a finished download, off the UI thread (half a gigabyte takes a while).
class FileCheck : public QThread
{
    Q_OBJECT
public:
    FileCheck(const QString &path, const QString &sha256, QObject *parent) :
        QThread(parent), m_path(path), m_expected(sha256), m_ok(false), m_stop(false) {}
    bool ok() const { return m_ok; }
    void stop() { m_stop = true; }
protected:
    virtual void run();
private:
    QString m_path, m_expected;
    bool m_ok;
    volatile bool m_stop;
};

// The downloadable country maps (github.com/akosjuhaszme/osm-country-packs): what is there, what
// is installed, and the download itself, of one country at a time.
// It comes in pieces with HTTP range requests, so
// a lost connection or a closed app continues where it stopped.
class OfflineMaps : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool any READ any NOTIFY changed)                    // at least one map is on the phone
    Q_PROPERTY(QVariantList countries READ countries NOTIFY countriesChanged)   // {id, name}
    Q_PROPERTY(QString country READ country WRITE setCountry NOTIFY changed)
    // About the chosen country:
    Q_PROPERTY(bool installed READ installed NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool canDownload READ canDownload NOTIFY changed)
    Q_PROPERTY(bool partial READ partial NOTIFY changed)            // a download can continue
    Q_PROPERTY(int percent READ percent NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(QString downloadSize READ downloadSize NOTIFY changed)
public:
    explicit OfflineMaps(QObject *parent = 0);
    virtual ~OfflineMaps();

    bool any() const { return !m_packs.isEmpty(); }
    QVariantList countries() const;
    QString country() const { return m_country; }
    void setCountry(const QString &id);         // ignored during a download
    bool installed() const;
    bool busy() const { return m_state != Idle; }
    bool canDownload() const;
    bool partial() const;
    int percent() const;
    QString status() const;
    QString downloadSize() const;

    QStringList packs() const { return m_packs; }
    // Changes whenever the packs do.
    QString stamp() const;

    Q_INVOKABLE void refresh();     // asks what is available
    Q_INVOKABLE void download();
    Q_INVOKABLE void cancel();      // keeps what is there, to continue later
    Q_INVOKABLE void remove();

signals:
    void changed();
    void countriesChanged();
    void packsChanged();

private slots:
    void onManifest();
    void onChunk();
    void nextChunk();
    void onChecked();

private:
    enum State { Idle, Loading, Checking };

    struct Offer { QString id, country, name, file, url, sha, date; qint64 size; };

    const Offer *offer() const;     // the chosen country's, 0 when the list isn't there
    QString installedValue(const char *what) const;
    QString packPath() const;
    void scan();
    void setMessage(const QString &text);
    void chunkFailed(const QString &why);
    QString partPath() const;

    QNetworkAccessManager *m_nam;
    QPointer<QNetworkReply> m_manifest, m_chunk;
    FileCheck *m_check;
    QTimer m_retry;
    State m_state;
    int m_failures;
    QString m_message;
    QVector<Offer> m_offers;
    QString m_country;
    qint64 m_done;
    QStringList m_packs;            // files on the phone
};

#endif /* OFFLINEMAPS_HPP_ */
