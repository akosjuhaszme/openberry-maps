#include "osmnoteclient.hpp"
#include "tlsnetworkaccessmanager.hpp"
#include <QNetworkReply>
#include <QNetworkRequest>
#include <bb/data/JsonDataAccess>

using namespace bb::data;

OsmNoteClient::OsmNoteClient(QObject *parent) :
    QObject(parent), m_nam(new TlsNetworkAccessManager(this))
{
}

void OsmNoteClient::createNote(double lat, double lon, const QString &text)
{
    if (m_reply) {
        m_reply->abort();
        m_reply->deleteLater();
    }

    QUrl url("https://api.openstreetmap.org/api/0.6/notes.json");
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
    request.setRawHeader("User-Agent", "OpenBerry Maps (BlackBerry 10)");

    QString fullText = text + "\n\n#OpenBerryMaps (BlackBerry 10)";

    QByteArray postData;
    postData.append("lat=" + QByteArray::number(lat, 'f', 7));
    postData.append("&lon=" + QByteArray::number(lon, 'f', 7));
    postData.append("&text=" + QUrl::toPercentEncoding(fullText));

    m_reply = m_nam->post(request, postData);
    connect(m_reply, SIGNAL(finished()), this, SLOT(onFinished()));
}

void OsmNoteClient::onFinished()
{
    if (!m_reply) return;

    int status = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (m_reply->error() == QNetworkReply::NoError && (status == 0 || status == 200 || status == 201)) {
        JsonDataAccess jda;
        QVariantMap res = jda.loadFromBuffer(m_reply->readAll()).toMap();
        QVariantMap properties = res.value("properties").toMap();
        qlonglong id = properties.value("id").toLongLong();
        if (id > 0) {
            emit noteCreated(QString("https://www.openstreetmap.org/note/%1").arg(id));
        } else {
            // Sometimes it's nested or directly under properties
            emit noteCreated(QString("https://www.openstreetmap.org/note/"));
        }
    } else {
        emit error(tr("Failed to send note: %1").arg(m_reply->errorString()));
    }
    m_reply->deleteLater();
}
