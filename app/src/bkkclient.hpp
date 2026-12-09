#ifndef BKKCLIENT_HPP_
#define BKKCLIENT_HPP_

#include <QObject>
#include <QVariantList>
#include <QElapsedTimer>
#include <QPointer>

class QNetworkAccessManager;
class QNetworkReply;

class BkkClient : public QObject
{
    Q_OBJECT
public:
    explicit BkkClient(QObject *parent = 0);

    void setApiKey(const QString &key);

    Q_INVOKABLE void departuresAt(double lat, double lon, const QString &routeShortName);

public slots:
    void onKeyChanged();

signals:
    void departuresReady(const QVariantList &list);
    void error(const QString &message);

private slots:
    void onReply();

private:
    QNetworkAccessManager *m_nam;
    QPointer<QNetworkReply> m_reply;
    QString m_apiKey;
    QElapsedTimer m_lastRequest;
    QString m_pendingRoute;
};

#endif
