#include "routeclient.hpp"
#include "polyline.hpp"
#include "bbportlog.hpp"
#ifdef BBPORT_HAVE_NATIVE_TLS
#include "tlsnetworkaccessmanager.hpp"
#endif

#include <QDate>
#include <QCoreApplication>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>
#include <QUrl>

#include <bb/data/JsonDataAccess>

namespace {

// Cap route requests to keep use of the public routing service reasonable.
const int kRoutesPerDay = 600;
const char kDefaultBaseUrl[] = "https://valhalla1.openstreetmap.de";

QString formatDistance(double m)
{
    if (m < 1000) return QCoreApplication::translate("RouteClient", "%1 m").arg(qRound(m / 10.0) * 10);
    return QCoreApplication::translate("RouteClient", "%1 km")
        .arg(m / 1000.0, 0, 'f', m < 10000 ? 1 : 0).replace('.', ',');
}

QString directionsLanguage()
{
    QString locale = QLocale::system().name().toLower();
    if (locale.startsWith("hu")) return "hu-HU";
    if (locale.startsWith("it")) return "it-IT";
    return "en-US";
}

QString maneuverName(int type)
{
    switch (type) {
    case 2: case 10: case 18: case 20: case 23: return "TURN_RIGHT";
    case 3: case 15: case 19: case 21: case 24: return "TURN_LEFT";
    case 9: return "SLIGHT_RIGHT";
    case 16: return "SLIGHT_LEFT";
    case 11: return "SHARP_RIGHT";
    case 14: return "SHARP_LEFT";
    case 12: case 13: return "UTURN";
    case 26: case 27: return "ROUNDABOUT";
    default: return "STRAIGHT";
    }
}

QString normalizedBaseUrl(const QString &value)
{
    QString result = value.trimmed();
    while (result.endsWith('/')) result.chop(1);
    QUrl url(result, QUrl::StrictMode);
    if (!url.isValid() || url.host().isEmpty() ||
        !url.userInfo().isEmpty() || !url.encodedQuery().isEmpty() || !url.fragment().isEmpty() ||
        (url.scheme() != "http" && url.scheme() != "https")) return QString();
    return result;
}

QString formatDuration(int secs)
{
    int min = qRound(secs / 60.0);
    if (min < 60) return QCoreApplication::translate("RouteClient", "%1 min").arg(qMax(1, min));
    return QCoreApplication::translate("RouteClient", "%1 h %2 min").arg(min / 60).arg(min % 60);
}

} // namespace

RouteClient::RouteClient(QObject *parent) :
    QObject(parent), m_nam(0), m_requestSerial(0), m_pendingRequest(false), m_pendingFromLat(0),
    m_pendingFromLon(0), m_pendingToLat(0), m_pendingToLon(0),
    m_pendingQuiet(false), m_busy(false), m_mode("DRIVE"), m_toLat(0),
    m_toLon(0), m_fromLat(0), m_fromLon(0), m_timeKind("now"), m_durationS(0)
{
    m_baseUrl = QString::fromLatin1(kDefaultBaseUrl);
    QString savedBaseUrl = QSettings().value("routing/baseUrl").toString();
    if (!savedBaseUrl.isEmpty()) {
        QString normalized = normalizedBaseUrl(savedBaseUrl);
        if (!normalized.isEmpty()) m_baseUrl = normalized;
    }
#ifdef BBPORT_HAVE_NATIVE_TLS
    m_nam = new TlsNetworkAccessManager(this);
#else
    m_nam = new QNetworkAccessManager(this);
#endif
}

void RouteClient::setBaseUrl(const QString &url)
{
    QString normalized = url.trimmed().isEmpty() ? QString::fromLatin1(kDefaultBaseUrl) :
                                                   normalizedBaseUrl(url);
    if (normalized.isEmpty() || normalized == m_baseUrl) return;
    m_baseUrl = normalized;
    QSettings().setValue("routing/baseUrl", m_baseUrl);
    emit baseUrlChanged();
}

QString RouteClient::summary() const
{
    if (m_points.isEmpty()) return QString();
    const QString sep = QString::fromUtf8("  \u00b7  ");
    if (m_mode == "TRANSIT") {
        QStringList lines;
        QString departure;
        for (int i = 0; i < m_steps.size(); ++i) {
            if (!m_steps.at(i).transit) continue;
            lines << m_steps.at(i).line;
            if (departure.isEmpty()) departure = m_steps.at(i).depTime;
        }
        QString s = formatDuration(m_durationS);
        if (!lines.isEmpty()) s += sep + lines.join(QString::fromUtf8(" \u2192 "));
        if (!departure.isEmpty()) s += sep + tr("Departs at %1").arg(departure);
        return s;
    }
    return formatDuration(m_durationS) + sep + formatDistance(totalMetres());
}

QVariantList RouteClient::stepsForUi() const
{
    QVariantList list;
    for (int i = 0; i < m_steps.size(); ++i) {
        const RouteStep &s = m_steps.at(i);
        QVariantMap m;
        if (s.transit) {
            m["instruction"] = s.vehicle + " " + s.line.section(' ', -1) +
                               (s.lineName.isEmpty() ? QString() : QString::fromUtf8(" \u00b7 ") + s.lineName) +
                               QString::fromUtf8(" \u2192 ") + s.headsign;
            m["distance"] = s.depTime + " " + s.depStop + QString::fromUtf8(" \u2192 ") + s.arrTime + " " + s.arrStop +
                            QString::fromUtf8(" \u00b7 ") + tr("%1 %2").arg(s.stops)
                                .arg(s.stops == 1 ? tr("stop") : tr("stops"));
        } else {
            m["instruction"] = s.instruction;
            m["distance"] = s.lengthM > 0 ? formatDistance(s.lengthM) : QString();
        }
        list << m;
    }
    return list;
}

void RouteClient::setBusy(bool busy)
{
    if (busy == m_busy) return;
    m_busy = busy;
    emit busyChanged();
}

bool RouteClient::allow()
{
    QSettings s;
    QString today = QDate::currentDate().toString(Qt::ISODate);
    int count = s.value("routes/day").toString() == today ? s.value("routes/count").toInt() : 0;
    if (count >= kRoutesPerDay) {
        emit error(tr("Daily route limit reached. Try again tomorrow."));
        return false;
    }
    s.setValue("routes/day", today);
    s.setValue("routes/count", count + 1);
    return true;
}

void RouteClient::plan(double fromLat, double fromLon, double toLat, double toLon, const QString &mode)
{
    QString routeMode = mode == "WALK" || mode == "BICYCLE" ? mode : "DRIVE";
    request(fromLat, fromLon, toLat, toLon, routeMode, false);
}

void RouteClient::changeMode(double fromLat, double fromLon, const QString &mode)
{
    if (m_points.isEmpty() && !m_busy) return;
    QString routeMode = mode == "WALK" || mode == "BICYCLE" ? mode : "DRIVE";
    request(fromLat, fromLon, m_toLat, m_toLon, routeMode, false);
}

void RouteClient::setTime(const QString &kind, const QDateTime &when)
{
    m_timeKind = kind;
    m_time = when;
    if (m_mode == "TRANSIT" && (!m_points.isEmpty() || m_busy))
        request(m_fromLat, m_fromLon, m_toLat, m_toLon, m_mode, false);
}

void RouteClient::replan(double fromLat, double fromLon)
{
    if (m_points.isEmpty()) return;
    request(fromLat, fromLon, m_toLat, m_toLon, m_mode, true);
}

void RouteClient::clear()
{
    ++m_requestSerial;
    m_pendingRequest = false;
    if (m_reply) m_reply->abort();
    m_points.clear();
    m_cum.clear();
    m_steps.clear();
    m_segColor.clear();
    m_segWalk.clear();
    m_durationS = 0;
    setBusy(false);
    emit routeChanged();
}

void RouteClient::request(double fromLat, double fromLon, double toLat, double toLon,
                          const QString &mode, bool quiet)
{
    if (!allow()) return;
    ++m_requestSerial;
    m_toLat = toLat;
    m_toLon = toLon;
    m_mode = mode;
    if (m_reply) {
        bool alreadyAborting = m_pendingRequest;
        QPointer<QNetworkReply> reply = m_reply;
        m_pendingRequest = true;
        m_pendingFromLat = fromLat;
        m_pendingFromLon = fromLon;
        m_pendingToLat = toLat;
        m_pendingToLon = toLon;
        m_pendingMode = mode;
        m_pendingBaseUrl = m_baseUrl;
        m_pendingQuiet = quiet;
        setBusy(!quiet);
        if (!alreadyAborting && reply && reply == m_reply) reply->abort();
        return;
    }

    startRequest(fromLat, fromLon, toLat, toLon, mode, m_baseUrl, quiet);
}

void RouteClient::startRequest(double fromLat, double fromLon, double toLat, double toLon,
                               const QString &mode, const QString &baseUrl, bool quiet)
{
    m_fromLat = fromLat;
    m_fromLon = fromLon;

    QVariantMap origin, destination, body, directions;
    origin["lat"] = fromLat;
    origin["lon"] = fromLon;
    destination["lat"] = toLat;
    destination["lon"] = toLon;
    QVariantList locations;
    locations << origin << destination;
    body["locations"] = locations;
    body["costing"] = mode == "WALK" ? "pedestrian" :
                      (mode == "BICYCLE" ? "bicycle" : "auto");
    body["alternates"] = 2;
    body["shape_format"] = "polyline6";
    directions["language"] = directionsLanguage();
    directions["units"] = "kilometers";
    body["directions_options"] = directions;
    QByteArray json;
    bb::data::JsonDataAccess jda;
    jda.saveToBuffer(body, &json);

    QUrl url(baseUrl);
    url.setPath(url.path() + "/route");
    QNetworkRequest req(url);
    req.setRawHeader("Content-Type", "application/json");
    req.setRawHeader("User-Agent", "OpenBerryMaps/0.1 (BlackBerry 10; open-source navigation)");
    m_reply = m_nam->post(req, json);
    m_reply->setProperty("quiet", quiet);
    m_reply->setProperty("routeSerial", m_requestSerial);
    connect(m_reply, SIGNAL(finished()), this, SLOT(onReply()));
    setBusy(!quiet);
}

void RouteClient::onReply()
{
    QNetworkReply *r = qobject_cast<QNetworkReply *>(sender());
    if (!r) return;
    r->deleteLater();
    if (r != m_reply) return;
    m_reply = 0;
    if (m_pendingRequest) {
        double fromLat = m_pendingFromLat, fromLon = m_pendingFromLon;
        double toLat = m_pendingToLat, toLon = m_pendingToLon;
        QString mode = m_pendingMode, baseUrl = m_pendingBaseUrl;
        bool quiet = m_pendingQuiet;
        m_pendingRequest = false;
        startRequest(fromLat, fromLon, toLat, toLon, mode, baseUrl, quiet);
        return;
    }
    int requestSerial = r->property("routeSerial").toInt();
    if (requestSerial != m_requestSerial) return;
    setBusy(false);
    if (requestSerial != m_requestSerial) return;
    if (r->error() == QNetworkReply::OperationCanceledError) return;
    bool quiet = r->property("quiet").toBool();
    int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    bb::data::JsonDataAccess jda;
    QVariantMap res = jda.loadFromBuffer(r->readAll()).toMap();
    QVariantMap trip = res.value("trip").toMap();
    if (status != 200 || trip.isEmpty()) {
        bbportLog(QString("[route] HTTP %1, Valhalla trip missing (%2: %3)")
                      .arg(status).arg(int(r->error())).arg(r->errorString()));
        if (!quiet) {
            if (r->error() == QNetworkReply::SslHandshakeFailedError)
                emit error(tr("The routing server refused the secure connection (%1).").arg(r->errorString()));
            else if (status == 0) emit error(tr("Route unavailable. Check your Wi-Fi or mobile data connection."));
            else if (status == 200) emit error(tr("No route found for this travel mode. Try another mode."));
            else emit error(tr("Route calculation failed (HTTP %1). Try again.").arg(status));
        }
        return;
    }
    QVariantList legs = trip.value("legs").toList();
    if (legs.isEmpty()) {
        if (!quiet) emit error(tr("Route received without geometry. Try again."));
        return;
    }
    QVariantMap leg = legs.first().toMap();
    QVector<QPointF> pts = polyline::decode(leg.value("shape").toByteArray(), 6);
    QVector<RouteStep> steps;
    QVariantList maneuvers = leg.value("maneuvers").toList();
    for (int i = 0; i < maneuvers.size(); ++i) {
        QVariantMap maneuver = maneuvers.at(i).toMap();
        RouteStep step;
        step.instruction = maneuver.value("instruction").toString();
        if (step.instruction.isEmpty())
            step.instruction = maneuver.value("verbal_pre_transition_instruction").toString();
        step.maneuver = maneuverName(maneuver.value("type").toInt());
        step.startM = maneuver.value("begin_shape_index").toInt();
        step.lengthM = maneuver.value("length").toDouble() * 1000.0;
        step.transit = false;
        step.stops = 0;
        steps.append(step);
    }
    if (pts.size() < 2) {
        if (!quiet) emit error(tr("Route received without geometry. Try again."));
        return;
    }
    QVector<double> cum(pts.size());
    cum[0] = 0;
    for (int i = 1; i < pts.size(); ++i) cum[i] = cum[i - 1] + polyline::distance(pts.at(i - 1), pts.at(i));
    for (int i = 0; i < steps.size(); ++i) {
        int idx = qBound(0, int(steps.at(i).startM), pts.size() - 1);
        steps[i].startM = cum.at(idx);
    }
    m_points = pts;
    m_cum = cum;
    m_steps = steps;
    m_segColor.fill(QColor(), qMax(0, pts.size() - 1));
    m_segWalk.fill(false, qMax(0, pts.size() - 1));
    m_durationS = trip.value("summary").toMap().value("time").toInt();
    bbportLog(QString("[route] %1 %2 m, %3 s, %4 passi, %5 punti%6")
                  .arg(m_mode).arg(totalMetres(), 0, 'f', 0).arg(m_durationS)
                  .arg(m_steps.size()).arg(m_points.size()).arg(quiet ? " (ricalcolo)" : ""));
    emit routeChanged();
}
