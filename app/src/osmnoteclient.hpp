#ifndef OSMNOTECLIENT_HPP_
#define OSMNOTECLIENT_HPP_

#include <QObject>
#include <QString>
#include <QUrl>
#include <QPointer>

class QNetworkAccessManager;
class QNetworkReply;

class OsmNoteClient : public QObject
{
    Q_OBJECT
public:
    explicit OsmNoteClient(QObject *parent = 0);

    Q_INVOKABLE void createNote(double lat, double lon, const QString &text);

signals:
    void noteCreated(const QString &url);
    void error(const QString &message);

private slots:
    void onFinished();

private:
    QNetworkAccessManager *m_nam;
    QPointer<QNetworkReply> m_reply;
};

#endif /* OSMNOTECLIENT_HPP_ */
