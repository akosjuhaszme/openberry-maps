#include "bkkclient.hpp"
#include "bbportlog.hpp"
#include "bkk_default_key.h"
#ifdef BBPORT_HAVE_NATIVE_TLS
#include "tlsnetworkaccessmanager.hpp"
#endif

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QDateTime>
#include <QSettings>
#include <bb/data/JsonDataAccess>

BkkClient::BkkClient(QObject *parent) :
    QObject(parent), m_nam(0)
{
    onKeyChanged();
#ifdef BBPORT_HAVE_NATIVE_TLS
    m_nam = new TlsNetworkAccessManager(this);
#else
    m_nam = new QNetworkAccessManager(this);
#endif
}

void BkkClient::setApiKey(const QString &key)
{
    m_apiKey = key;
}

void BkkClient::onKeyChanged()
{
    // The user's own key (Settings) wins; otherwise the key built in by CI.
    m_apiKey = QSettings().value("services/bkkApiKey").toString().trimmed();
    if (m_apiKey.isEmpty())
        m_apiKey = QString::fromLatin1(OBM_BKK_DEFAULT_KEY);
}

void BkkClient::departuresAt(double lat, double lon, const QString &routeShortName)
{
    if (m_apiKey.isEmpty()) return;
    if (m_lastRequest.isValid() && m_lastRequest.elapsed() < 10000) return;

    if (m_reply) m_reply->abort();

    m_pendingRoute = routeShortName;
    m_lastRequest.start();

    QUrl url("https://futar.bkk.hu/api/query/v1/ws/otp/api/where/arrivals-and-departures-for-location.json");
    url.addQueryItem("key", m_apiKey);
    url.addQueryItem("lat", QString::number(lat, 'f', 6));
    url.addQueryItem("lon", QString::number(lon, 'f', 6));
    url.addQueryItem("radius", "150");
    url.addQueryItem("minutesBefore", "0");
    url.addQueryItem("minutesAfter", "40");
    url.addQueryItem("limit", "30");
    url.addQueryItem("version", "4");
    url.addQueryItem("appVersion", "openberrymaps");

    QNetworkRequest req(url);
    req.setRawHeader("User-Agent", "OpenBerryMaps/0.1 (+https://github.com/akosjuhaszme/openberry-maps)");

    m_reply = m_nam->get(req);
    connect(m_reply, SIGNAL(finished()), this, SLOT(onReply()));
}

void BkkClient::onReply()
{
    QNetworkReply *r = qobject_cast<QNetworkReply *>(sender());
    if (!r) return;
    r->deleteLater();
    if (r != m_reply) return;

    int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status != 200) {
        bbportLog(QString("[bkk] HTTP %1 error").arg(status));
        emit error(tr("BKK real-time data unavailable (HTTP %1).").arg(status));
        return;
    }

    bb::data::JsonDataAccess jda;
    QVariantMap res = jda.loadFromBuffer(r->readAll()).toMap();
    QVariantMap data = res.value("data").toMap();
    QVariantMap entry = data.value("entry").toMap();
    QVariantList stopTimes = entry.value("stopTimes").toList();
    QVariantMap references = data.value("references").toMap();
    QVariantMap trips = references.value("trips").toMap();
    QVariantMap routes = references.value("routes").toMap();

    QVariantList result;
    qint64 now = QDateTime::currentMSecsSinceEpoch() / 1000;

    for (int i = 0; i < stopTimes.size(); ++i) {
        QVariantMap st = stopTimes.at(i).toMap();
        QString tripId = st.value("tripId").toString();
        QVariantMap trip = trips.value(tripId).toMap();
        QString routeId = trip.value("routeId").toString();
        QString shortName = routes.value(routeId).toMap().value("shortName").toString();

        if (shortName == m_pendingRoute) {
            qint64 scheduled = st.value("departureTime").toLongLong();
            qint64 predicted = st.value("predictedDepartureTime").toLongLong();
            qint64 actual = (predicted > 0) ? predicted : scheduled;

            QVariantMap m;
            m["minutes"] = qMax(0, int((actual - now) / 60));
            m["delayed"] = (predicted > 0) && (predicted - scheduled > 120);
            result << m;
            if (result.size() >= 3) break;
        }
    }

    bbportLog(QString("[bkk] HTTP 200, %1 departures").arg(result.size()));
    emit departuresReady(result);
}
