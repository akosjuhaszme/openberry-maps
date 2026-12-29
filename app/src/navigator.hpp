#ifndef NAVIGATOR_HPP_
#define NAVIGATOR_HPP_

#include "offroute.hpp"
#include "detourwatch.hpp"

#include <QObject>
#include <QString>
#include <QTimer>
#include <QElapsedTimer>
#include <QSet>
#include <QStringList>
#include <QVariantList>

class RouteClient;
class LocationService;
class MapController;
class VoiceGuide;
namespace bb { namespace device { class VibrationController; } }

// Turn-by-turn guidance on the planned route (PROGETTO.md §7.3, §22).
//
// Each fix is projected onto the route (map-matching on the nearest segment
// around the last position); from that come the next manoeuvre and its
// distance, remaining time/distance and ETA. While driving the route is
// periodically recalculated, and when the GPS position is old or imprecise
// the precise manoeuvre guidance is suspended (degraded state).
// Leaving the route (3 fixes farther than max(35 m, 2x accuracy)) reroutes.
class Navigator : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    Q_PROPERTY(bool arrived READ arrived NOTIFY guidanceChanged)
    Q_PROPERTY(bool degraded READ degraded NOTIFY guidanceChanged)
    Q_PROPERTY(QString glyph READ glyph NOTIFY guidanceChanged)
    Q_PROPERTY(QString distanceText READ distanceText NOTIFY guidanceChanged)
    Q_PROPERTY(QString instruction READ instruction NOTIFY guidanceChanged)
    Q_PROPERTY(QString remainingText READ remainingText NOTIFY guidanceChanged)
    Q_PROPERTY(QString street READ street NOTIFY guidanceChanged)   // street we are on now
    Q_PROPERTY(QString speedText READ speedText NOTIFY guidanceChanged)
    Q_PROPERTY(int speedLimit READ speedLimit NOTIFY guidanceChanged)
    // Current speed as a bare number for the on-map bubble (-1 = hide) and
    // whether it is over the limit right now (bubble number turns red).
    Q_PROPERTY(int speedKmh READ speedKmh NOTIFY guidanceChanged)
    Q_PROPERTY(bool overSpeed READ overSpeed NOTIFY guidanceChanged)
    Q_PROPERTY(bool speedWarn READ speedWarn WRITE setSpeedWarn NOTIFY speedWarnChanged)
    // Maneuver icon (asset URL, "" = show the glyph text instead), roundabout
    // exit number (0 = none) and the icon of a manoeuvre right after it.
    Q_PROPERTY(QString maneuverIcon READ maneuverIcon NOTIFY guidanceChanged)
    Q_PROPERTY(int roundaboutExit READ roundaboutExit NOTIFY guidanceChanged)
    Q_PROPERTY(QString thenIcon READ thenIcon NOTIFY guidanceChanged)
    // The driver keeps leaving a route with a motorway: offer to avoid motorways.
    Q_PROPERTY(bool askMotorway READ askMotorway NOTIFY askMotorwayChanged)
    Q_PROPERTY(QVariantList lanes READ lanes NOTIFY guidanceChanged)
public:
    Navigator(RouteClient *route, LocationService *loc, MapController *map, QObject *parent = 0);

    bool active() const { return m_active; }
    bool arrived() const { return m_arrived; }
    bool degraded() const { return m_degraded; }
    QString glyph() const { return m_glyph; }
    QString distanceText() const { return m_distanceText; }
    QString instruction() const { return m_instruction; }
    QString remainingText() const { return m_remainingText; }
    QString street() const { return m_street; }
    QString speedText() const { return m_speedText; }
    int speedLimit() const { return m_speedLimit; }
    int speedKmh() const { return m_speedKmh; }
    bool overSpeed() const { return m_overSpeed; }
    bool speedWarn() const;
    void setSpeedWarn(bool on);
    QString maneuverIcon() const { return m_icon; }
    int roundaboutExit() const { return m_exitNo; }
    QString thenIcon() const { return m_thenIcon; }
    QVariantList lanes() const { return m_lanes; }

    bool askMotorway() const { return m_askTimer.isActive(); }

    // Guiding along the route with a good position (progressMetres() can be used).
    bool onRoute() const { return m_active && !m_arrived && !m_degraded && !m_offRoute.lost(); }
    double progressMetres() const { return m_progressM; }

    void setVoice(VoiceGuide *voice) { m_voice = voice; }

    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    // Recalculate from the current position now (keyboard R).
    Q_INVOKABLE void reroute();
    // The answer "yes" to askMotorway: a new route without motorways, this trip only.
    Q_INVOKABLE void avoidMotorways();

signals:
    void activeChanged();
    void guidanceChanged();
    void speedWarnChanged();
    void askMotorwayChanged();

private slots:
    void onFix();
    void onRouteChanged();
    void onReplanFailed();
    void onRefreshTimer();

private:
    void update();
    void pushRouteBearing();
    bool matchPosition(double *offRouteM);
    bool requestReroute(const char *why);
    void hideMotorwayQuestion();
    static QString glyphFor(const QString &maneuver);
    static QString iconFor(const QString &maneuver);
    // Says a prompt once per trip: clip ids for the offline voice, text for
    // the TTS server.
    void speakOnce(const QString &key, const QString &text, const QStringList &clips);

    RouteClient *m_route;
    LocationService *m_loc;
    MapController *m_map;
    bb::device::VibrationController *m_vibra;
    QTimer m_refresh;
    QElapsedTimer m_sinceReroute;
    QElapsedTimer m_tripTimer;
    bool m_active, m_arrived, m_degraded;
    int m_segment;          // index of the route segment last matched
    double m_progressM;     // metres travelled along the route
    OffRoute m_offRoute;
    DetourWatch m_detours;
    int m_detourTrip;           // RouteClient::tripId() m_detours is about
    QElapsedTimer m_clock;
    QTimer m_askTimer;          // runs while the motorway question is shown
    bool m_leftRoute;           // the route being asked for follows a deviation
    bool m_avoidPending;        // "avoid motorways" was tapped, its route has not come yet
    bool m_rerouteFailed;   // the last request for a new route got no answer
    int m_tripMin;          // trip duration, fixed at the arrival
    int m_vibratedStep;
    VoiceGuide *m_voice;
    QSet<QString> m_spoken;     // prompts already said on this trip
    bool m_wasDegraded;
    bool m_gpsWarned;       // "weak GPS" was said; say "restored" once it is back
    QString m_glyph, m_distanceText, m_instruction, m_remainingText, m_street, m_speedText;
    int m_speedLimit;
    int m_speedKmh;
    bool m_overSpeed;
    int m_overCount;
    bool m_overWarned;
    QString m_icon, m_thenIcon;
    QVariantList m_lanes;
    int m_exitNo;
};

#endif /* NAVIGATOR_HPP_ */
