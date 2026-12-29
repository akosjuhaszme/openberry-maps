#ifndef OFFLINEMAPS_HPP_
#define OFFLINEMAPS_HPP_

#include <QFile>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QThread>
#include <QTimer>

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

// The downloadable map pack (tools/maps, "map-data" release): what is there, what is
// installed, and the download itself. It comes in pieces with HTTP range requests, so
// a lost connection or a closed app continues where it stopped.
class OfflineMaps : public QObject
{
    Q_OBJECT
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

    bool installed() const { return !m_packs.isEmpty(); }
    bool busy() const { return m_state != Idle; }
    bool canDownload() const { return m_state == Idle && m_size > 0 && m_sha != m_installedSha; }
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
    void packsChanged();

private slots:
    void onManifest();
    void onChunk();
    void nextChunk();
    void onChecked();

private:
    enum State { Idle, Loading, Checking };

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
    // Offered by the server.
    QString m_file, m_url, m_sha, m_date;
    qint64 m_size, m_done;
    // On the phone.
    QStringList m_packs;
    QString m_installedSha, m_installedDate;
};

#endif /* OFFLINEMAPS_HPP_ */
