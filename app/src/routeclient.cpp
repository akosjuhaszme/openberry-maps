#include "routeclient.hpp"
#include "polyline.hpp"
#include "bbportlog.hpp"
#include "lanes.hpp"
#include "streetname.hpp"
#ifdef BBPORT_HAVE_NATIVE_TLS
#include "tlsnetworkaccessmanager.hpp"
#endif

#include <string>
#include <vector>

#include <QDate>
#include <QDir>
#include <QFile>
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
const int kMaxBlockRounds = 4;           // requests at most to find a way without a missing vignette
const int kReplanPatienceMs = 30000;    // give up on an unanswered request after this
const char kDefaultBaseUrl[] = "https://valhalla1.openstreetmap.de";
const char kDefaultTransitBaseUrl[] = "https://api.transitous.org";

QString formatDistance(double m)
{
    if (m < 1000) return QCoreApplication::translate("RouteClient", "%1 m").arg(qRound(m / 10.0) * 10);
    return QCoreApplication::translate("RouteClient", "%1 km")
        .arg(QLocale::system().toString(m / 1000.0, 'f', m < 10000 ? 1 : 0));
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
    // Valhalla maneuver types (docs: turn-by-turn API, "maneuver types").
    switch (type) {
    case 2: case 10: return "TURN_RIGHT";
    case 3: case 15: return "TURN_LEFT";
    case 9: return "SLIGHT_RIGHT";
    case 16: return "SLIGHT_LEFT";
    case 11: return "SHARP_RIGHT";
    case 14: return "SHARP_LEFT";
    case 12: case 13: return "UTURN";
    case 4: return "DESTINATION";
    case 5: return "DESTINATION_RIGHT";
    case 6: return "DESTINATION_LEFT";
    case 18: return "RAMP_RIGHT";
    case 19: return "RAMP_LEFT";
    case 20: return "EXIT_RIGHT";
    case 21: return "EXIT_LEFT";
    case 23: return "KEEP_RIGHT";
    case 24: return "KEEP_LEFT";
    case 25: case 37: case 38: return "MERGE";
    case 26: return "ROUNDABOUT";
    case 27: return "ROUNDABOUT_EXIT";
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

QString transitVehicleName(const QString &mode)
{
    if (mode == "BUS") return QCoreApplication::translate("RouteClient", "Bus");
    if (mode == "COACH") return QCoreApplication::translate("RouteClient", "Coach");
    if (mode == "TRAM") return QCoreApplication::translate("RouteClient", "Tram");
    if (mode == "SUBWAY" || mode == "METRO") return QCoreApplication::translate("RouteClient", "Metro");
    if (mode == "RAIL" || mode == "SUBURBAN" || mode == "REGIONAL_RAIL" ||
        mode == "REGIONAL_FAST_RAIL" || mode == "LONG_DISTANCE" ||
        mode == "HIGHSPEED_RAIL" || mode == "NIGHT_RAIL")
        return QCoreApplication::translate("RouteClient", "Train");
    if (mode == "FERRY") return QCoreApplication::translate("RouteClient", "Ferry");
    if (mode == "FUNICULAR" || mode == "AERIAL_LIFT" || mode == "CABLE_CAR")
        return QCoreApplication::translate("RouteClient", "Cable car");
    if (mode == "AIRPLANE") return QCoreApplication::translate("RouteClient", "Plane");
    if (mode == "WALK" || mode == "FOOT") return QCoreApplication::translate("RouteClient", "Walk");
    return QCoreApplication::translate("RouteClient", "Transit");
}

QDateTime transitDateTime(const QVariant &value)
{
    // MOTIS sends UTC like "2026-12-08T09:15:00Z" (sometimes with ".000").
    QString text = value.toString();
    QString core = text.left(19);
    QDateTime time = QDateTime::fromString(core, "yyyy-MM-dd'T'HH:mm:ss");
    if (!time.isValid()) return QDateTime();
    if (text.endsWith('Z')) {
        time.setTimeSpec(Qt::UTC);
    } else if (text.length() >= 25 && (text.at(text.length() - 6) == '+' || text.at(text.length() - 6) == '-')) {
        int sign = text.at(text.length() - 6) == '-' ? -1 : 1;
        int offMin = text.mid(text.length() - 5, 2).toInt() * 60 + text.right(2).toInt();
        time.setTimeSpec(Qt::UTC);
        time = time.addSecs(-sign * offMin * 60);
    }
    return time.toLocalTime();
}

QString transitTime(const QVariant &value)
{
    const QDateTime time = transitDateTime(value);
    return time.isValid() ? time.toString("HH:mm") : value.toString();
}

// Minutes between MOTIS "startTime" and "scheduledStartTime" (both ISO strings
// in the same zone). Returns 0 when either is missing or invalid.
int transitDelayMinutes(const QVariant &actual, const QVariant &scheduled)
{
    QDateTime a = QDateTime::fromString(actual.toString().left(19), "yyyy-MM-dd'T'HH:mm:ss");
    QDateTime s = QDateTime::fromString(scheduled.toString().left(19), "yyyy-MM-dd'T'HH:mm:ss");
    if (!a.isValid() || !s.isValid()) return 0;
    return static_cast<int>(s.secsTo(a) / 60);
}

QString coordinates(double lat, double lon)
{
    return QString::number(lat, 'f', 6) + "," + QString::number(lon, 'f', 6);
}

bool transitItinerary(const QVariantMap &itinerary, QVector<QPointF> *points,
                      QVector<double> *cumulative, QVector<RouteStep> *steps,
                      QVector<QColor> *segmentColors, QVector<bool> *segmentWalk,
                      int *duration)
{
    QVariantList legs = itinerary.value("legs").toList();
    if (legs.isEmpty()) return false;

    int totalDuration = itinerary.value("duration").toInt();
    bool haveDuration = totalDuration > 0;
    for (int i = 0; i < legs.size(); ++i) {
        QVariantMap leg = legs.at(i).toMap();
        QString mode = leg.value("mode").toString().toUpper();
        bool walking = mode == "WALK" || mode == "FOOT";
        QVariantMap geometry = leg.value("legGeometry").toMap();
        int precision = geometry.value("precision", 5).toInt();
        if (precision != 5 && precision != 6) precision = 5;
        QVector<QPointF> legPoints =
            polyline::decode(geometry.value("points").toByteArray(), precision);
        QColor color;
        QString routeColor = leg.value("routeColor").toString();
        if (!routeColor.isEmpty()) color = QColor("#" + routeColor);
        QVariantMap from = leg.value("from").toMap();
        QVariantMap to = leg.value("to").toMap();

        RouteStep step;
        step.transit = !walking;
        step.line = leg.value("routeShortName").toString();
        step.lineName = leg.value("routeLongName").toString();
        if (step.line.isEmpty()) step.line = step.lineName;
        step.vehicle = transitVehicleName(mode);
        step.headsign = leg.value("headsign").toString();
        if (step.headsign.isEmpty()) step.headsign = leg.value("tripHeadsign").toString();
        step.depStop = from.value("name").toString();
        step.depTime = transitTime(leg.value("startTime"));
        step.arrStop = to.value("name").toString();
        step.arrTime = transitTime(leg.value("endTime"));
        if (!walking && leg.value("realTime").toBool()) {
            int late = transitDelayMinutes(leg.value("startTime"), leg.value("scheduledStartTime"));
            if (late > 0)
                step.depTime += QString::fromLatin1(" (+%1)").arg(late);
        }
        // "intermediateStops" leaves out the last one: "get off in 0 stops" for a ride to the next stop.
        step.stops = walking ? 0 : leg.value("intermediateStops").toList().size() + 1;
        step.color = color;
        step.depPoint = QPointF(from.value("lon").toDouble(), from.value("lat").toDouble());
        step.maneuver = "STRAIGHT";
        step.startM = cumulative->isEmpty() ? 0 : cumulative->last();
        step.lengthM = 0;
        if (walking) {
            if (step.arrStop.isEmpty() || step.arrStop.toUpper() == "END")
                step.instruction = QCoreApplication::translate("RouteClient", "Walk to your destination");
            else
                step.instruction = QCoreApplication::translate("RouteClient", "Walk to %1").arg(step.arrStop);
        }

        int first = 0;
        if (!points->isEmpty() && !legPoints.isEmpty() &&
            polyline::distance(points->last(), legPoints.first()) < 0.1) first = 1;
        for (int j = first; j < legPoints.size(); ++j) {
            if (points->isEmpty()) {
                cumulative->append(0);
            } else {
                segmentColors->append(color);
                segmentWalk->append(walking);
                cumulative->append(cumulative->last() +
                                   polyline::distance(points->last(), legPoints.at(j)));
            }
            points->append(legPoints.at(j));
        }
        if (!cumulative->isEmpty())
            step.lengthM = cumulative->last() - step.startM;
        steps->append(step);
        if (!haveDuration) totalDuration += leg.value("duration").toInt();
    }
    if (points->size() < 2) return false;
    *duration = totalDuration;
    return true;
}

} // namespace

RouteClient::RouteClient(QObject *parent) :
    QObject(parent), m_nam(0), m_busy(false), m_mode("DRIVE"), m_toLat(0), m_toLon(0),
    m_fromLat(0), m_fromLon(0), m_headingDeg(-1), m_timeKind("now"), m_durationS(0),
    m_usesMotorway(false), m_tripAvoidMotorways(false), m_tripId(0), m_blockRounds(0), m_blocksFailed(false)
{
    m_baseUrl = QString::fromLatin1(kDefaultBaseUrl);
    QString savedBaseUrl = QSettings().value("routing/baseUrl").toString();
    if (!savedBaseUrl.isEmpty()) {
        QString normalized = normalizedBaseUrl(savedBaseUrl);
        if (!normalized.isEmpty()) m_baseUrl = normalized;
    }
    m_transitBaseUrl = QString::fromLatin1(kDefaultTransitBaseUrl);
    savedBaseUrl = QSettings().value("transit/baseUrl").toString();
    if (!savedBaseUrl.isEmpty()) {
        QString normalized = normalizedBaseUrl(savedBaseUrl);
        if (!normalized.isEmpty()) m_transitBaseUrl = normalized;
    }
    m_bkkApiKey = QSettings().value("services/bkkApiKey").toString();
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

QVariantMap RouteClient::firstTransitLeg() const
{
    QVariantMap m;
    for (int i = 0; i < m_steps.size(); ++i) {
        if (!m_steps.at(i).transit) continue;
        m["line"] = m_steps.at(i).line;
        m["lat"] = m_steps.at(i).depPoint.y();
        m["lon"] = m_steps.at(i).depPoint.x();
        break;
    }
    return m;
}

void RouteClient::setTransitBaseUrl(const QString &url)
{
    QString normalized = url.trimmed().isEmpty() ? QString::fromLatin1(kDefaultTransitBaseUrl) :
                                                   normalizedBaseUrl(url);
    if (normalized.isEmpty() || normalized == m_transitBaseUrl) return;
    m_transitBaseUrl = normalized;
    QSettings().setValue("transit/baseUrl", m_transitBaseUrl);
    emit transitBaseUrlChanged();
}

QString RouteClient::bkkApiKey() const
{
    return m_bkkApiKey;
}

void RouteClient::setBkkApiKey(const QString &key)
{
    QString trimmed = key.trimmed();
    if (trimmed == m_bkkApiKey) return;
    m_bkkApiKey = trimmed;
    QSettings().setValue("services/bkkApiKey", m_bkkApiKey);
    emit bkkApiKeyChanged();
}

bool RouteClient::avoid(const QString &kind) const
{
    return QSettings().value("routing/avoid_" + kind, false).toBool();
}

bool RouteClient::setAvoid(const QString &kind, bool on)
{
    if (avoid(kind) == on) return false;
    QSettings().setValue("routing/avoid_" + kind, on);
    return true;
}

bool RouteClient::vignettesOnly() const
{
    return QSettings().value("routing/vignettesOnly", false).toBool();
}

void RouteClient::setVignettesOnly(bool on)
{
    QSettings().setValue("routing/vignettesOnly", on);
}

QStringList RouteClient::vignetteCounties() const
{
    // As written in app/assets/vignettes/hu.csv. Nógrád has no motorway, so no vignette either.
    return QString::fromUtf8("Bács-Kiskun|Baranya|Békés|Borsod-Abaúj-Zemplén|Csongrád-Csanád|Fejér|"
                             "Győr-Moson-Sopron|Hajdú-Bihar|Heves|Jász-Nagykun-Szolnok|Komárom-Esztergom|Pest|"
                             "Somogy|Szabolcs-Szatmár-Bereg|Tolna|Vas|Veszprém|Zala").split('|');
}

bool RouteClient::hasVignette(const QString &county) const
{
    return QSettings().value("routing/vignettes").toStringList().contains(county);
}

void RouteClient::setVignette(const QString &county, bool on)
{
    QStringList owned = QSettings().value("routing/vignettes").toStringList();
    owned.removeAll(county);
    if (on) owned << county;
    QSettings().setValue("routing/vignettes", owned);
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
            QString line = s.line.isEmpty() ? s.lineName : s.line;
            QString instruction = s.vehicle;
            if (!line.isEmpty()) instruction += " " + line.section(' ', -1);
            if (!s.lineName.isEmpty() && s.lineName != line && s.lineName.length() <= 24)
                instruction += QString::fromUtf8(" \u00b7 ") + s.lineName;
            if (!s.headsign.isEmpty()) instruction += QString::fromUtf8(" \u2192 ") + s.headsign;
            m["instruction"] = instruction;

            QString depStop = s.depStop;
            if (depStop.toUpper() == "START") depStop = QString();

            m["distance"] = s.depTime + (depStop.isEmpty() ? "" : " " + depStop) +
                            QString::fromUtf8(" \u2192 ") + s.arrTime + " " + s.arrStop +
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
    m_toLat = toLat;
    m_toLon = toLon;
    m_tripAvoidMotorways = false;
    ++m_tripId;
    m_mode = mode == "WALK" || mode == "BICYCLE" || mode == "TRANSIT" ? mode : "DRIVE";
    request(fromLat, fromLon, false);
}

void RouteClient::changeMode(double fromLat, double fromLon, const QString &mode)
{
    if (m_points.isEmpty() && !m_busy) return;
    m_mode = mode == "WALK" || mode == "BICYCLE" || mode == "TRANSIT" ? mode : "DRIVE";
    request(fromLat, fromLon, false);
}

void RouteClient::setTime(const QString &kind, const QDateTime &when)
{
    m_timeKind = kind == "depart" || kind == "arrive" ? kind : "now";
    m_time = when;
    if (m_mode == "TRANSIT" && (!m_points.isEmpty() || m_busy)) request(m_fromLat, m_fromLon, false);
}

void RouteClient::avoidMotorwaysThisTrip()
{
    m_tripAvoidMotorways = true;
    // An answer still on its way was asked for with motorways.
    QNetworkReply *reply = m_reply;
    m_reply = 0;
    if (reply) reply->abort();
}

bool RouteClient::replan(double fromLat, double fromLon, double headingDeg)
{
    if (m_points.isEmpty()) return false;
    // On a weak connection an answer can take longer than the time between two
    // attempts: replacing the request each time would mean it never arrives.
    if (m_reply && m_reply->isRunning() && m_sinceRequest.elapsed() < kReplanPatienceMs) return false;
    request(fromLat, fromLon, true, headingDeg);
    return true;
}

void RouteClient::clear()
{
    // Cleared first: an answer that is already on its way must not bring the route back.
    QNetworkReply *reply = m_reply;
    QNetworkReply *limitsReply = m_limitsReply;
    m_reply = 0;
    m_limitsReply = 0;
    if (reply) reply->abort();
    if (limitsReply) limitsReply->abort();
    m_points.clear();
    m_cum.clear();
    m_steps.clear();
    m_segColor.clear();
    m_segWalk.clear();
    m_durationS = 0;
    m_usesMotorway = false;
    m_tripAvoidMotorways = false;
    m_arrival = QDateTime();
    m_limits.clear();
    m_shape.clear();
    setBusy(false);
    emit routeChanged();
    emit speedLimitsChanged();
}

void RouteClient::request(double fromLat, double fromLon, bool quiet, double headingDeg)
{
    m_fromLat = fromLat;
    m_fromLon = fromLon;
    m_headingDeg = headingDeg;
    m_blocks.clear();
    m_blockRounds = 0;
    m_blocksFailed = false;
    send(quiet);
}

bool RouteClient::avoidUncovered(const QVector<QPointF> &points, const QVariantList &maneuvers, bool quiet, double *leftover)
{
    *leftover = 0;
    if (m_mode != "DRIVE" || !vignettesOnly() || points.size() < 2) return false;
    if (m_vignettes.empty()) {
        QFile file(QDir::currentPath() + "/app/native/assets/vignettes/hu.csv");
        if (file.open(QIODevice::ReadOnly)) {
            const QByteArray data = file.readAll();
            m_vignettes.load(std::string(data.constData(), data.size()));
        }
    }
    const int n = points.size();
    std::vector<double> lats(n), lons(n);
    std::vector<char> toll(n, 0);
    for (int i = 0; i < n; ++i) {
        lats[i] = points.at(i).y();
        lons[i] = points.at(i).x();
    }
    for (int i = 0; i < maneuvers.size(); ++i) {
        const QVariantMap m = maneuvers.at(i).toMap();
        if (!m.value("toll").toBool()) continue;
        const int last = qMin(n - 1, m.value("end_shape_index").toInt());
        for (int j = qMax(0, m.value("begin_shape_index").toInt()); j <= last; ++j) toll[j] = 1;
    }
    std::set<std::string> owned;
    const QStringList counties = QSettings().value("routing/vignettes").toStringList();
    for (int i = 0; i < counties.size(); ++i) owned.insert(counties.at(i).toUtf8().constData());
    const std::vector<Vignettes::Stretch> stretches = m_vignettes.uncovered(&lats[0], &lons[0], &toll[0], n, owned);
    for (size_t i = 0; i < stretches.size(); ++i) *leftover += stretches[i].metres;
    if (stretches.empty()) return false;
    const bool again = !m_blocksFailed && m_blockRounds < kMaxBlockRounds - 1 && Vignettes::block(stretches, &m_blocks);
    bbportLog(QString("[route] %1 km of motorway without a vignette, %2").arg(*leftover / 1000.0, 0, 'f', 1)
                  .arg(again ? QString("asking again with %1 blocks").arg(int(m_blocks.size())) : QString("kept")));
    if (!again) return false;
    ++m_blockRounds;
    m_reply = 0;        // this answer is done with, nothing to abort
    send(quiet);
    return true;
}

void RouteClient::send(bool quiet)
{
    if (!allow()) return;
    m_sinceRequest.start();
    if (m_reply) m_reply->abort();
    const double fromLat = m_fromLat, fromLon = m_fromLon, headingDeg = m_headingDeg;

    QNetworkRequest req;
    if (m_mode == "TRANSIT") {
        QUrl url(m_transitBaseUrl);
        url.setPath(url.path() + "/api/v6/plan");
        url.addQueryItem("fromPlace", coordinates(fromLat, fromLon));
        url.addQueryItem("toPlace", coordinates(m_toLat, m_toLon));
        url.addQueryItem("detailedLegs", "true");
        url.addQueryItem("detailedTransfers", "true");
        if (m_timeKind != "now" && m_time.isValid()) {
            url.addQueryItem("time", m_time.toUTC().toString("yyyy-MM-dd'T'HH:mm:ss") + "Z");
            url.addQueryItem("arriveBy", m_timeKind == "arrive" ? "true" : "false");
        }
        req.setUrl(url);
        req.setRawHeader("User-Agent",
                         "OpenBerryMaps/0.1 (+https://github.com/akosjuhaszme/openberry-maps)");
        m_reply = m_nam->get(req);
    } else {
        QVariantMap origin, destination, body, directions;
        origin["lat"] = fromLat;
        origin["lon"] = fromLon;
        if (headingDeg >= 0 && m_mode == "DRIVE") {
            origin["heading"] = qRound(headingDeg) % 360;
            origin["heading_tolerance"] = 60;
        }
        destination["lat"] = m_toLat;
        destination["lon"] = m_toLon;
        QVariantList locations;
        locations << origin << destination;
        body["locations"] = locations;
        if (!m_blocks.empty() && m_mode == "DRIVE") {
            QVariantList blocks;
            for (size_t i = 0; i < m_blocks.size(); ++i) {
                QVariantMap p;
                p["lat"] = m_blocks[i].lat;
                p["lon"] = m_blocks[i].lon;
                blocks << p;
            }
            body["exclude_locations"] = blocks;
        }
        body["costing"] = m_mode == "WALK" ? "pedestrian" :
                          (m_mode == "BICYCLE" ? "bicycle" : "auto");
        if (m_mode == "DRIVE") {
            body["turn_lanes"] = true;
            QVariantMap autoOpts;
            if (avoid("tolls")) autoOpts["use_tolls"] = 0.0;
            if (avoid("highways") || m_tripAvoidMotorways) autoOpts["use_highways"] = 0.0;
            if (avoid("ferries")) autoOpts["use_ferry"] = 0.0;
            if (avoid("unpaved")) autoOpts["exclude_unpaved"] = true;
            if (!autoOpts.isEmpty()) {
                QVariantMap costingOptions;
                costingOptions["auto"] = autoOpts;
                body["costing_options"] = costingOptions;
            }
        }
        body["shape_format"] = "polyline6";
        directions["language"] = directionsLanguage();
        directions["units"] = "kilometers";
        body["directions_options"] = directions;
        QByteArray json;
        bb::data::JsonDataAccess jda;
        jda.saveToBuffer(body, &json);

        QUrl url(m_baseUrl);
        url.setPath(url.path() + "/route");
        req.setUrl(url);
        req.setRawHeader("Content-Type", "application/json");
        req.setRawHeader("User-Agent", "OpenBerryMaps/0.1 (BlackBerry 10; open-source navigation)");
        m_reply = m_nam->post(req, json);
    }
    m_reply->setProperty("quiet", quiet);
    connect(m_reply, SIGNAL(finished()), this, SLOT(onReply()));
    if (!quiet) setBusy(true);
}

void RouteClient::onReply()
{
    QNetworkReply *r = qobject_cast<QNetworkReply *>(sender());
    if (!r) return;
    r->deleteLater();
    if (r != m_reply) return;
    setBusy(false);
    if (r->error() == QNetworkReply::OperationCanceledError) return;
    bool quiet = r->property("quiet").toBool();
    int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    bb::data::JsonDataAccess jda;
    QVariantMap res = jda.loadFromBuffer(r->readAll()).toMap();
    if (m_mode == "TRANSIT") {
        QVariantList itineraries = res.value("itineraries").toList();
        if (status != 200 || itineraries.isEmpty()) {
            bbportLog(QString("[route] HTTP %1, Transitous itinerary missing (%2: %3)")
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
        QVector<QPointF> points;
        QVector<double> cumulative;
        QVector<RouteStep> steps;
        QVector<QColor> colors;
        QVector<bool> walking;
        int duration = 0;
        if (!transitItinerary(itineraries.first().toMap(), &points, &cumulative,
                              &steps, &colors, &walking, &duration)) {
            if (!quiet) emit error(tr("Route received without geometry. Try again."));
            return;
        }
        m_points = points;
        m_cum = cumulative;
        m_steps = steps;
        m_segColor = colors;
        m_segWalk = walking;
        m_durationS = duration;
        m_usesMotorway = false;
        m_arrival = transitDateTime(itineraries.first().toMap().value("endTime"));
        bbportLog(QString("[route] TRANSIT %1 m, %2 s, %3 passi, %4 punti%5")
                      .arg(totalMetres(), 0, 'f', 0).arg(m_durationS)
                      .arg(m_steps.size()).arg(m_points.size()).arg(quiet ? " (ricalcolo)" : ""));
        emit routeChanged();
        return;
    }
    QVariantMap trip = res.value("trip").toMap();
    if (status != 200 || trip.isEmpty()) {
        bbportLog(QString("[route] HTTP %1, Valhalla trip missing (%2: %3)")
                      .arg(status).arg(int(r->error())).arg(r->errorString()));
        if (status >= 400 && status < 500 && status != 429 && !m_blocks.empty()) {
            // No way around the blocked motorways: better the plain route than none.
            m_blocks.clear();
            m_blocksFailed = true;
            m_reply = 0;
            send(quiet);
            return;
        }
        if (quiet) {
            emit replanFailed();
        } else {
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
        if (quiet) emit replanFailed();
        else emit error(tr("Route received without geometry. Try again."));
        return;
    }
    QVariantMap leg = legs.first().toMap();
    QVector<QPointF> pts = polyline::decode(leg.value("shape").toByteArray(), 6);
    QVector<RouteStep> steps;
    QVariantList maneuvers = leg.value("maneuvers").toList();
    double noVignetteM = 0;
    if (avoidUncovered(pts, maneuvers, quiet, &noVignetteM)) return;
    m_shape = m_mode == "DRIVE" ? leg.value("shape").toByteArray() : QByteArray();
    for (int i = 0; i < maneuvers.size(); ++i) {
        QVariantMap maneuver = maneuvers.at(i).toMap();
        RouteStep step;
        step.instruction = maneuver.value("instruction").toString();
        if (step.instruction.isEmpty())
            step.instruction = maneuver.value("verbal_pre_transition_instruction").toString();
        step.maneuver = maneuverName(maneuver.value("type").toInt());
        {
            QVariantList names = maneuver.value("street_names").toList();
            QStringList parts;
            for (int n = 0; n < names.size() && n < 2; ++n) parts << names.at(n).toString();
            step.street = parts.join(" / ");
            // begin_street_names: only there when the name changes soon after the turn.
            const QVariantList begin = maneuver.value("begin_street_names").toList();
            if (!begin.isEmpty()) names = begin;
            std::vector<std::string> all;
            for (int n = 0; n < names.size(); ++n) all.push_back(names.at(n).toString().toUtf8().constData());
            const QString onto = QString::fromUtf8(StreetName::choose(all).c_str());
            if (step.maneuver == "ROUNDABOUT_EXIT" && !steps.isEmpty() &&
                steps.last().maneuver == "ROUNDABOUT")
                steps.last().turnOnto = onto;       // said when entering: the street to leave by
            else if (step.maneuver != "ROUNDABOUT" && step.maneuver != "UTURN" &&
                     !step.maneuver.startsWith("DESTINATION"))
                step.turnOnto = onto;
        }
        step.roundaboutExit = maneuver.value("roundabout_exit_count").toInt();
        {
            QVariantList lanesList = maneuver.value("lanes").toList();
            for (int l = 0; l < lanesList.size(); ++l) {
                QVariantMap lane = lanesList.at(l).toMap();
                int d = lane.value("directions").toInt();
                int v = lane.value("valid").toInt();
                int a = lane.value("active").toInt();
                QVariantMap m;
                m["icon"] = QString("asset:///maneuvers/") + QString::fromLatin1(Lanes::iconName(d, v, a).c_str()) + ".png";
                m["use"] = Lanes::use(v, a);
                step.lanes.append(m);
            }
        }
        step.startM = maneuver.value("begin_shape_index").toInt();
        step.lengthM = maneuver.value("length").toDouble() * 1000.0;
        step.transit = false;
        step.stops = 0;
        steps.append(step);
    }
    if (pts.size() < 2) {
        if (quiet) emit replanFailed();
        else emit error(tr("Route received without geometry. Try again."));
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
    m_arrival = QDateTime();
    m_cum = cum;
    m_steps = steps;
    m_segColor.fill(QColor(), qMax(0, pts.size() - 1));
    m_segWalk.fill(false, qMax(0, pts.size() - 1));
    const QVariantMap tripSummary = trip.value("summary").toMap();
    m_durationS = tripSummary.value("time").toInt();
    m_usesMotorway = tripSummary.value("has_highway").toBool();
    bbportLog(QString("[route] %1 %2 m, %3 s, %4 passi, %5 punti%6%7")
                  .arg(m_mode).arg(totalMetres(), 0, 'f', 0).arg(m_durationS)
                  .arg(m_steps.size()).arg(m_points.size()).arg(quiet ? " (ricalcolo)" : "")
                  .arg(!tripSummary.contains("has_highway") ? ", motorway unknown"
                                                            : (m_usesMotorway ? ", motorway" : "")));
    m_limits.clear();       // they belong to the old geometry
    emit routeChanged();
    requestLimits();
    if (noVignetteM > 0 && !quiet) emit error(tr("This route uses a motorway you have no county vignette for."));
}

void RouteClient::requestLimits()
{
    if (m_limitsReply) m_limitsReply->abort();
    m_limits.clear();
    emit speedLimitsChanged();
    if (m_mode != "DRIVE" || m_shape.isEmpty()) return;
    QVariantMap body, filters;
    body["encoded_polyline"] = QString::fromLatin1(m_shape);
    body["shape_format"] = "polyline6";
    body["shape_match"] = "map_snap";
    body["costing"] = "auto";
    QVariantList attrs;
    attrs << "edge.speed_limit" << "edge.length";
    filters["attributes"] = attrs;
    filters["action"] = "include";
    body["filters"] = filters;
    QByteArray json;
    bb::data::JsonDataAccess jda;
    jda.saveToBuffer(body, &json);
    QUrl url(m_baseUrl);
    url.setPath(url.path() + "/trace_attributes");
    QNetworkRequest req(url);
    req.setRawHeader("Content-Type", "application/json");
    req.setRawHeader("User-Agent", "OpenBerryMaps/0.1 (BlackBerry 10; open-source navigation)");
    m_limitsReply = m_nam->post(req, json);
    connect(m_limitsReply, SIGNAL(finished()), this, SLOT(onLimitsReply()));
}

void RouteClient::onLimitsReply()
{
    QNetworkReply *r = qobject_cast<QNetworkReply *>(sender());
    if (!r) return;
    r->deleteLater();
    if (r != m_limitsReply) return;
    const int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (r->error() != QNetworkReply::NoError || status != 200) {
        bbportLog(QString("[speed] trace_attributes failed: HTTP %1").arg(status));
        return;
    }
    bb::data::JsonDataAccess jda;
    QVariantList edges = jda.loadFromBuffer(r->readAll()).toMap().value("edges").toList();
    m_limits.clear();
    int known = 0;
    for (int i = 0; i < edges.size(); ++i) {
        QVariantMap e = edges.at(i).toMap();
        const int limit = e.value("speed_limit").toInt();   // km/h; missing -> 0
        if (limit > 0) ++known;
        m_limits.addEdge(e.value("length").toDouble() * 1000.0, limit);   // length is in km
    }
    bbportLog(QString("[speed] %1 edges, %2 with a limit").arg(edges.size()).arg(known));
    emit speedLimitsChanged();
}
