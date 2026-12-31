#include "navigator.hpp"
#include "routebearing.hpp"
#include "routeclient.hpp"
#include "locationservice.hpp"
#include "mapcontroller.hpp"
#include "voiceguide.hpp"
#include "voiceprompt.hpp"
#include "bbportlog.hpp"

#include <vector>

#include <QDateTime>
#include <QCoreApplication>
#include <QLocale>
#include <QRegExp>
#include <QSettings>
#include <QtCore/qmath.h>

#include <bb/device/VibrationController>
#include <bb/multimedia/SystemSound>

namespace {

const int kRefreshMs = 15000;          // Refresh active driving routes periodically.
const double kDrivingSpeed = 3.0;      // m/s: below this the periodic refresh is skipped
const int kMinRerouteGapMs = 10000;
const int kAskMotorwayMs = 20000;       // how long the motorway question stays

QString formatDistance(double m)
{
    if (m < 0) return QString::fromUtf8("\u2013");
    if (m < 1000) return QCoreApplication::translate("Navigator", "%1 m").arg(qMax(10, qRound(m / 10.0) * 10));
    return QCoreApplication::translate("Navigator", "%1 km")
        .arg(QLocale::system().toString(m / 1000.0, 'f', m < 10000 ? 1 : 0));
}

// Distance as spoken: "500 metri", "un chilometro", "1,5 chilometri".
QString spokenDistance(double m)
{
    if (m < 1000) return QCoreApplication::translate("Navigator", "%1 meters").arg(qMax(50, qRound(m / 50.0) * 50));
    double km = qRound(m / 100.0) / 10.0;
    if (km == 1.0) return QCoreApplication::translate("Navigator", "one kilometer");
    return QCoreApplication::translate("Navigator", "%1 kilometers")
        .arg(QLocale::system().toString(km, 'f', km == int(km) ? 0 : 1));
}

QStringList toQt(const std::vector<std::string> &ids)
{
    QStringList out;
    for (size_t i = 0; i < ids.size(); ++i) out << QString::fromUtf8(ids[i].c_str());
    return out;
}

QString lowerFirst(const QString &s)
{
    return s.isEmpty() ? s : s.left(1).toLower() + s.mid(1);
}

// Local planar approximation around `ref` (metres), good enough for snapping.
void toMetres(const QPointF &p, const QPointF &ref, double *x, double *y)
{
    *x = (p.x() - ref.x()) * 111320.0 * qCos(ref.y() * M_PI / 180.0);
    *y = (p.y() - ref.y()) * 110540.0;
}

} // namespace

Navigator::Navigator(RouteClient *route, LocationService *loc, MapController *map, QObject *parent) :
    QObject(parent), m_route(route), m_loc(loc), m_map(map),
    m_vibra(new bb::device::VibrationController(this)),
    m_active(false), m_arrived(false), m_degraded(false),
    m_segment(0), m_progressM(0), m_detourTrip(-1), m_leftRoute(false), m_avoidPending(false),
    m_rerouteFailed(false), m_tripMin(0), m_vibratedStep(-1),
    m_voice(0), m_wasDegraded(false), m_gpsWarned(false), m_exitNo(0),
    m_speedLimit(0), m_speedKmh(-1), m_overSpeed(false), m_overCount(0), m_overWarned(false)
{
    connect(m_loc, SIGNAL(updated()), this, SLOT(onFix()));
    connect(m_route, SIGNAL(routeChanged()), this, SLOT(onRouteChanged()));
    connect(m_route, SIGNAL(replanFailed()), this, SLOT(onReplanFailed()));
    m_clock.start();
    m_askTimer.setSingleShot(true);
    m_askTimer.setInterval(kAskMotorwayMs);
    connect(&m_askTimer, SIGNAL(timeout()), this, SIGNAL(askMotorwayChanged()));
    m_refresh.setInterval(kRefreshMs);
    connect(&m_refresh, SIGNAL(timeout()), this, SLOT(onRefreshTimer()));
}

void Navigator::start()
{
    if (!m_route->hasRoute() || m_active) return;
    m_active = true;
    m_arrived = false;
    m_segment = 0;
    m_progressM = 0;
    m_offRoute.reset();
    if (m_detourTrip != m_route->tripId()) {    // not for End and Start on the same trip
        m_detourTrip = m_route->tripId();
        m_detours.newTrip(m_clock.elapsed() / 1000.0);
    }
    m_leftRoute = false;
    m_avoidPending = false;
    m_rerouteFailed = false;
    m_vibratedStep = -1;
    m_spoken.clear();
    m_wasDegraded = false;
    m_gpsWarned = false;
    m_speedLimit = 0;
    m_speedKmh = -1;
    m_overSpeed = false;
    m_overCount = 0;
    m_overWarned = false;
    m_sinceReroute.start();
    m_tripTimer.start();
    pushRouteBearing();
    m_map->setNavigating(true);
    // No periodic refresh: Valhalla has no live traffic, so re-requesting the
    // same route every few seconds would only load the public server.
    // Rerouting still happens when the user leaves the route.
    bbportLog("[nav] avviata (" + m_route->mode() + ")");
    emit activeChanged();
    const QVector<RouteStep> &steps = m_route->routeSteps();
    if (m_route->mode() == "TRANSIT")
        speakOnce("start", tr("Public transport route started."), QStringList() << "transit_started");
    else
        speakOnce("start", tr("Route started.") + (steps.isEmpty() ? QString() : " " + steps.at(0).instruction),
                  QStringList() << "route_started");
    update();
}

void Navigator::speakOnce(const QString &key, const QString &text, const QStringList &clips)
{
    if (!m_voice || m_spoken.contains(key)) return;
    m_spoken.insert(key);
    m_voice->prompt(clips, text);
}

void Navigator::reroute()
{
    if (!m_active || m_route->mode() == "TRANSIT") return;
    if (m_sinceReroute.elapsed() < kMinRerouteGapMs || !m_loc->hasFix()) return;
    if (m_voice) m_voice->prompt(QStringList() << "recalculating", tr("Recalculating route."));
    requestReroute("manuale");
}

void Navigator::stop()
{
    if (!m_active) return;
    m_active = false;
    m_avoidPending = false;
    hideMotorwayQuestion();
    m_refresh.stop();
    m_map->setNavigating(false);
    bbportLog("[nav] terminata");
    emit activeChanged();
}

void Navigator::onRouteChanged()
{
    // The map draws whatever route exists, guided or not.
    m_map->setRoute(m_route->points(), m_route->segmentColors(), m_route->segmentWalk());
    if (!m_active) return;
    if (!m_route->hasRoute()) {
        stop();
        return;
    }
    m_avoidPending = false;
    if (m_leftRoute) {
        m_leftRoute = false;
        if (m_route->mode() == "DRIVE" &&
            m_detours.onReroute(m_clock.elapsed() / 1000.0, m_route->usesMotorway())) {
            bbportLog("[nav] asking whether to avoid motorways");
            bb::multimedia::SystemSound::play(bb::multimedia::SystemSound::GeneralNotification);
            m_askTimer.start();
            emit askMotorwayChanged();
        }
    }
    if (!m_route->usesMotorway()) hideMotorwayQuestion();
    // New geometry (reroute): match again from the start of it.
    m_segment = 0;
    m_progressM = 0;
    m_offRoute.reset();
    m_rerouteFailed = false;
    m_vibratedStep = -1;        // steps are numbered anew: no turn alert may be skipped
    if (m_arrived && m_route->totalMetres() > 100) {
        m_arrived = false;      // going on after an arrival
        m_spoken.remove("arrived");
        m_tripTimer.restart();
    }
    update();
    pushRouteBearing();
}

void Navigator::onReplanFailed()
{
    if (!m_active) return;
    m_rerouteFailed = true;
    update();
}

void Navigator::onFix()
{
    if (m_active) update();
}

void Navigator::onRefreshTimer()
{
    if (m_active && !m_arrived && m_loc->hasFix() && m_loc->speed() > kDrivingSpeed)
        requestReroute("aggiornamento periodico");
}

bool Navigator::requestReroute(const char *why)
{
    if (m_sinceReroute.elapsed() < kMinRerouteGapMs || !m_loc->hasFix()) return false;
    // Moving: keep going the way we are heading (GPS course is good > 3 m/s).
    const double heading = m_loc->headingValid() && m_loc->speed() > 3.0 ? m_loc->heading() : -1;
    if (!m_route->replan(m_loc->latitude(), m_loc->longitude(), heading)) return false;
    m_sinceReroute.restart();
    bbportLog(QString("[nav] ricalcolo: %1").arg(why));
    return true;
}

void Navigator::hideMotorwayQuestion()
{
    if (!m_askTimer.isActive()) return;
    m_askTimer.stop();
    emit askMotorwayChanged();
}

void Navigator::avoidMotorways()
{
    if (!m_active || !m_askTimer.isActive()) return;
    hideMotorwayQuestion();
    bbportLog("[nav] avoiding motorways on this trip");
    m_route->avoidMotorwaysThisTrip();
    m_leftRoute = false;
    m_avoidPending = true;      // update() asks again until the route arrives
    if (m_voice) m_voice->prompt(QStringList() << "recalculating", tr("Recalculating route."));
    if (!m_loc->hasFix()) return;
    const double heading = m_loc->headingValid() && m_loc->speed() > 3.0 ? m_loc->heading() : -1;
    // The driver asked: no waiting for the gap between automatic requests.
    if (m_route->replan(m_loc->latitude(), m_loc->longitude(), heading)) m_sinceReroute.restart();
}

void Navigator::pushRouteBearing()
{
    const QVector<QPointF> &pts = m_route->points();
    const QVector<double> &cum = m_route->cumulative();
    const int n = qMin(pts.size(), cum.size());
    if (n < 2) { m_map->setRouteBearing(-1); return; }
    std::vector<double> lats(n), lons(n), c(n);
    for (int i = 0; i < n; ++i) { lats[i] = pts.at(i).y(); lons[i] = pts.at(i).x(); c[i] = cum.at(i); }
    const double look = m_route->mode() == "DRIVE" ? 50.0 : 30.0;
    m_map->setRouteBearing(RouteBearing::ahead(&lats[0], &lons[0], &c[0], n, m_progressM, look));
}

bool Navigator::matchPosition(double *offRouteM)
{
    const QVector<QPointF> &pts = m_route->points();
    const QVector<double> &cum = m_route->cumulative();
    if (pts.size() < 2 || !m_loc->hasFix()) return false;
    const QPointF me(m_loc->longitude(), m_loc->latitude());

    double best = 1e18, bestProgress = m_progressM;
    int bestSeg = m_segment;
    // Search forward from the last match first (cheap, avoids jumping onto a
    // nearby parallel part of the route); fall back to the whole route.
    for (int pass = 0; pass < 2; ++pass) {
        int from = pass == 0 ? qMax(0, m_segment - 5) : 0;
        int to = pass == 0 ? qMin(pts.size() - 1, m_segment + 80) : pts.size() - 1;
        for (int i = from; i < to; ++i) {
            double ax, ay, bx, by;
            toMetres(pts.at(i), me, &ax, &ay);
            toMetres(pts.at(i + 1), me, &bx, &by);
            double dx = bx - ax, dy = by - ay;
            double len2 = dx * dx + dy * dy;
            double t = len2 > 0 ? qBound(0.0, -(ax * dx + ay * dy) / len2, 1.0) : 0;
            double px = ax + t * dx, py = ay + t * dy;
            double d = qSqrt(px * px + py * py);
            if (d < best) {
                best = d;
                bestSeg = i;
                bestProgress = cum.at(i) + t * (cum.at(i + 1) - cum.at(i));
            }
        }
        if (best < 100) break;
    }
    m_segment = bestSeg;
    m_progressM = bestProgress;
    *offRouteM = best;
    return true;
}

void Navigator::update()
{
    if (!m_active || !m_route->hasRoute()) return;
    const double total = m_route->totalMetres();
    double off = 0;
    bool matched = matchPosition(&off);
    m_degraded = !m_loc->reliable();
    if (matched && !m_degraded) {
        const QVector<double> &cum = m_route->cumulative();
        if (m_segment + 1 < cum.size()) {
            const double len = cum.at(m_segment + 1) - cum.at(m_segment);
            m_map->setRouteProgress(m_segment, len > 0 ? (m_progressM - cum.at(m_segment)) / len : 0, m_progressM);
        }
    }
    if (matched && !m_degraded) pushRouteBearing();

    const double remaining = qMax(0.0, total - m_progressM);
    const bool atEnd = matched && !m_degraded && OffRoute::arrived(remaining, off, m_loc->accuracy());
    // After the arrival (looking for a parking place) nothing is recalculated any more.
    if (matched && !m_degraded && !m_arrived && !atEnd && m_route->mode() != "TRANSIT") {
        if (m_offRoute.onFix(off, m_loc->accuracy())) {
            if (m_sinceReroute.elapsed() >= kMinRerouteGapMs && m_offRoute.announce() && m_voice)
                m_voice->prompt(QStringList() << "recalculating", tr("Recalculating route."));
            if (requestReroute("fuori percorso")) m_leftRoute = true;
        } else if (!m_offRoute.lost()) {
            m_rerouteFailed = false;
        }
        if (m_avoidPending) requestReroute("avoiding motorways");
    }

    m_street.clear();
    m_speedText.clear();
    m_speedKmh = -1;
    m_overSpeed = false;
    if (m_loc->hasFix() && !m_degraded && m_loc->speed() >= 0 &&
        (m_route->mode() == "DRIVE" || m_route->mode() == "BICYCLE")) {
        m_speedKmh = qRound(m_loc->speed() * 3.6);
        m_speedText = tr("%1 km/h").arg(m_speedKmh);
    }

    const int newLimit = (m_route->mode() == "DRIVE" && !m_degraded) ? m_route->speedLimits().limitAt(m_progressM) : 0;
    if (newLimit != m_speedLimit) {
        m_speedLimit = newLimit;
        m_overCount = 0;
        m_overWarned = false;   // re-arm when the limit changes
    }
    if (m_speedLimit > 0 && m_loc->hasFix() && m_loc->speed() >= 0) {
        const double kmh = m_loc->speed() * 3.6;
        m_overSpeed = SpeedLimits::isOver(kmh, m_speedLimit);
        if (m_overSpeed) {
            if (++m_overCount >= 3 && !m_overWarned) {
                m_overWarned = true;
                if (QSettings().value("nav/speedWarn", true).toBool()) {
                    bb::multimedia::SystemSound::play(bb::multimedia::SystemSound::GeneralNotification);
                    bbportLog(QString("[speed] over limit: %1 km/h in %2").arg(qRound(kmh)).arg(m_speedLimit));
                }
            }
        } else {
            m_overCount = 0;
            if (kmh <= m_speedLimit) m_overWarned = false;   // back under the limit: re-arm
        }
    }

    m_icon.clear();
    m_thenIcon.clear();
    m_lanes.clear();
    m_exitNo = 0;
    if (m_arrived || atEnd) {
        if (!m_arrived) {
            m_arrived = true;
            hideMotorwayQuestion();
            m_tripMin = qMax(1, qRound(m_tripTimer.elapsed() / 60000.0));
            m_refresh.stop();
            m_vibra->start(100, 600);
            speakOnce("arrived", tr("You have arrived at your destination."), QStringList() << "arrived");
            bbportLog("[nav] arrivato");
        }
        m_glyph = QString::fromUtf8("\u25c9");
        m_icon = iconFor("DESTINATION");
        m_distanceText = QString();
        m_instruction = tr("You have arrived at your destination");
        const QString tripDur = m_tripMin < 60 ? tr("%1 min").arg(m_tripMin)
                                               : tr("%1 h %2 min").arg(m_tripMin / 60).arg(m_tripMin % 60);
        m_remainingText = tr("Trip: %1 · %2").arg(formatDistance(total)).arg(tripDur);
        emit guidanceChanged();
        return;
    }

    // The next manoeuvre is the start of the step after the current one.
    const QVector<RouteStep> &steps = m_route->routeSteps();
    int next = -1;
    for (int i = 0; i < steps.size(); ++i) {
        if (steps.at(i).startM > m_progressM + 1) { next = i; break; }
    }
    double toNext = next >= 0 ? steps.at(next).startM - m_progressM : remaining;
    int current = next > 0 ? next - 1 : (next < 0 ? steps.size() - 1 : -1);
    m_street = current >= 0 && !steps.at(current).transit && !m_degraded ? steps.at(current).street : QString();

    if (m_degraded && !m_wasDegraded) {
        const QString key = QString("gps%1").arg(qRound(m_progressM / 200));
        if (m_route->mode() != "TRANSIT") {
            if (!m_spoken.contains(key)) m_gpsWarned = true;
            speakOnce(key, tr("Weak GPS signal."), QStringList() << "gps_weak");
        }
    } else if (!m_degraded && m_wasDegraded && m_gpsWarned) {
        m_gpsWarned = false;
        if (m_voice) m_voice->prompt(QStringList() << "gps_back", tr("GPS signal restored."));
    }
    m_wasDegraded = m_degraded;
    // A step's identity that survives the 15 s reroutes of the same route:
    // its instruction plus its distance from the destination.
    const QString nextKey = next >= 0 ? steps.at(next).instruction + "@" +
                                        QString::number(qRound((total - steps.at(next).startM) / 50.0))
                                      : QString();
    const bool driving = m_route->mode() == "DRIVE";

    if (current >= 0 && steps.at(current).transit) {
        // On board: timetable information, valid even without GPS (underground).
        const RouteStep &s = steps.at(current);
        m_glyph = s.line;
        m_distanceText = s.arrTime.isEmpty() ? QString() : tr("Get off at %1").arg(s.arrTime);
        m_instruction = tr("%1 → %2: get off at %3 (%4 %5)")
                            .arg(s.vehicle).arg(s.headsign).arg(s.arrStop).arg(s.stops)
                            .arg(s.stops == 1 ? tr("stop") : tr("stops"));
        speakOnce("board:" + s.depStop + s.line, tr("Get off at %1 in %2 %3.")
                  .arg(s.arrStop).arg(s.stops).arg(s.stops == 1 ? tr("stop") : tr("stops")), QStringList());
    } else if (next >= 0 && steps.at(next).transit && !m_degraded) {
        // Walking to the stop: say what to catch and when.
        const RouteStep &s = steps.at(next);
        m_glyph = QString::fromUtf8("\u2191");
        m_distanceText = formatDistance(toNext);
        m_instruction = tr("Go to stop %1: %2 → %3").arg(s.depStop).arg(s.line).arg(s.headsign) +
                        (s.depTime.isEmpty() ? QString() : tr(" at %1").arg(s.depTime));
        if (toNext <= 30) {
            QString number = s.line;
            number.remove(QRegExp("^(M|Bus |Tram |Treno )"));
            speakOnce("stop:" + s.depStop + s.line, tr("At stop %1, take %2 %3 toward %4%5.")
                      .arg(s.depStop).arg(s.vehicle).arg(number).arg(s.headsign)
                      .arg(s.depTime.isEmpty() ? QString() : tr(", at %1").arg(s.depTime)), QStringList());
        }
    } else if (m_degraded) {
        // Safety: an uncertain position must not drive precise instructions.
        m_glyph = QString::fromUtf8("\u26a0");
        m_distanceText = QString();
        m_instruction = tr("Weak GPS signal: guidance paused");
    } else if (m_offRoute.lost() && m_rerouteFailed) {
        // The old instructions no longer apply, and there is no new route yet.
        m_glyph = QString::fromUtf8("\u26a0");
        m_distanceText = QString();
        m_instruction = tr("Off the route. No new route yet, trying again…");
    } else if (next >= 0) {
        m_glyph = glyphFor(steps.at(next).maneuver);
        m_icon = iconFor(steps.at(next).maneuver);
        if (m_route->mode() == "DRIVE" && toNext <= 500) m_lanes = steps.at(next).lanes;
        if (steps.at(next).maneuver == "ROUNDABOUT") m_exitNo = steps.at(next).roundaboutExit;
        m_distanceText = formatDistance(toNext);
        m_instruction = steps.at(next).instruction;
        // Spoken: once well before the manoeuvre, once right at it.
        const double farAt = driving ? 550 : 170, farMin = driving ? 200 : 60, nearAt = driving ? 120 : 30;
        // Offline clips: "then" + the following manoeuvre when it comes
        // right after this one.
        std::string thenManeuver;
        int thenExit = 0;
        if (next + 1 < steps.size() && steps.at(next + 1).startM - steps.at(next).startM < 150) {
            thenManeuver = steps.at(next + 1).maneuver.toStdString();
            thenExit = steps.at(next + 1).roundaboutExit;
        }
        if (!VoicePrompt::actionClip(thenManeuver, thenExit).empty())
            m_thenIcon = iconFor(steps.at(next + 1).maneuver);
        const std::string maneuver = steps.at(next).maneuver.toStdString();
        const int exitNo = steps.at(next).roundaboutExit;
        // The name once per turn: in the far prompt, or at the turn when there was none.
        const std::string onto = m_spoken.contains("far:" + nextKey)
            ? std::string() : std::string(steps.at(next).turnOnto.toUtf8().constData());
        if (toNext <= farAt && toNext >= farMin)
            speakOnce("far:" + nextKey, tr("In %1, %2").arg(spokenDistance(toNext), lowerFirst(steps.at(next).instruction)),
                      toQt(VoicePrompt::manoeuvre(maneuver, exitNo, toNext, thenManeuver, thenExit, onto)));
        else if (toNext <= nearAt)
            speakOnce("near:" + nextKey, steps.at(next).instruction,
                      toQt(VoicePrompt::manoeuvre(maneuver, exitNo, -1, thenManeuver, thenExit, onto)));
        double warnAt = m_route->mode() == "DRIVE" ? 80 : 25;
        if (toNext < warnAt && m_vibratedStep != next) {
            m_vibratedStep = next;
            // Turn alert: a short system chime instead of vibration (Akos,
            // 2026-12-07); it follows the phone's notification volume/profile.
            bb::multimedia::SystemSound::play(bb::multimedia::SystemSound::GeneralNotification);
        }
    } else {
        m_glyph = QString::fromUtf8("\u25c9");
        m_icon = iconFor("DESTINATION");
        m_distanceText = formatDistance(toNext);
        m_instruction = tr("Destination");
    }

    int secs = total > 0 ? int(m_route->durationSecs() * remaining / total) : 0;
    const QDateTime now = QDateTime::currentDateTime();
    // Public transport arrives by its timetable; waiting at a stop covers no distance.
    if (m_route->arrival() > now) secs = now.secsTo(m_route->arrival());
    QString eta = now.addSecs(secs).toString("HH:mm");
    int min = qMax(1, qRound(secs / 60.0));
    QString dur = min < 60 ? tr("%1 min").arg(min) : tr("%1 h %2 min").arg(min / 60).arg(min % 60);
    m_remainingText = dur + QString::fromUtf8("  \u00b7  ") + formatDistance(remaining) +
                      QString::fromUtf8("  \u00b7  ") + tr("Arrival %1").arg(eta);
    emit guidanceChanged();
}

QString Navigator::iconFor(const QString &m)
{
    // Drawn by tools/icons/make_maneuver_icons.py, one per maneuverName().
    return "asset:///maneuvers/" + (m.isEmpty() ? QString("STRAIGHT") : m) + ".png";
}

QString Navigator::glyphFor(const QString &m)
{
    // Plain arrows (U+2190 block) render with the system font on BB10.
    if (m.contains("UTURN")) return QString::fromUtf8("\u21b6");
    if (m.contains("ROUNDABOUT")) return QString::fromUtf8("\u21bb");
    if (m.contains("SHARP_LEFT") || m == "TURN_LEFT") return QString::fromUtf8("\u2190");
    if (m.contains("SHARP_RIGHT") || m == "TURN_RIGHT") return QString::fromUtf8("\u2192");
    if (m.contains("LEFT")) return QString::fromUtf8("\u2196");
    if (m.contains("RIGHT")) return QString::fromUtf8("\u2197");
    return QString::fromUtf8("\u2191");
}

bool Navigator::speedWarn() const { return QSettings().value("nav/speedWarn", true).toBool(); }
void Navigator::setSpeedWarn(bool on)
{
    if (on == speedWarn()) return;
    QSettings().setValue("nav/speedWarn", on);
    emit speedWarnChanged();
}
