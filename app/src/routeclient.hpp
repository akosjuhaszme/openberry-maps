#ifndef ROUTECLIENT_HPP_
#define ROUTECLIENT_HPP_

#include <QObject>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>
#include <QPointer>
#include <QDateTime>
#include <QElapsedTimer>
#include <QtGui/QColor>
#include "speedlimits.hpp"
#include "vignettes.hpp"

class QNetworkAccessManager;
class QNetworkReply;

// Valhalla routing client. Every step records its start along the route
// geometry, for the Navigator's "next manoeuvre in N m" guidance.
struct RouteStep
{
    RouteStep() : roundaboutExit(0), startM(0), lengthM(0), transit(false), stops(0) {}
    QString instruction;
    QString maneuver;
    QString street;     // street name(s) of this step, "" if unnamed
    QString turnOnto;   // the one name to say at its manoeuvre, "" for none
    int roundaboutExit; // 1-based exit for ROUNDABOUT, 0 = unknown
    double startM;      // metres from the route start, along the geometry
    double lengthM;
    // Public transport leg (travelMode TRANSIT), empty otherwise.
    bool transit;
    QString line;       // "M3", "Bus 90", ...
    QString lineName;   // "Linea Gialla"
    QString vehicle;    // "Metropolitana"
    QString headsign;   // direction
    QString depStop, depTime, arrStop, arrTime;   // local times "22:25"
    int stops;          // to ride, the one to get off at included
    QColor color;
    QPointF depPoint;   // boarding stop (lon, lat), transit only
    QVariantList lanes;
};

class RouteClient : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool hasRoute READ hasRoute NOTIFY routeChanged)
    Q_PROPERTY(QString summary READ summary NOTIFY routeChanged)
    Q_PROPERTY(QVariantList steps READ stepsForUi NOTIFY routeChanged)
    Q_PROPERTY(QString mode READ mode NOTIFY routeChanged)
    Q_PROPERTY(QString baseUrl READ baseUrl WRITE setBaseUrl NOTIFY baseUrlChanged)
    Q_PROPERTY(QString transitBaseUrl READ transitBaseUrl WRITE setTransitBaseUrl NOTIFY transitBaseUrlChanged)
    Q_PROPERTY(QString bkkApiKey READ bkkApiKey WRITE setBkkApiKey NOTIFY bkkApiKeyChanged)
public:
    explicit RouteClient(QObject *parent = 0);

    bool busy() const { return m_busy; }
    bool hasRoute() const { return !m_points.isEmpty(); }
    QString summary() const;
    QVariantList stepsForUi() const;
    QString mode() const { return m_mode; }
    QString baseUrl() const { return m_baseUrl; }
    QString transitBaseUrl() const { return m_transitBaseUrl; }
    void setBaseUrl(const QString &url);
    void setTransitBaseUrl(const QString &url);

    QString bkkApiKey() const;
    void setBkkApiKey(const QString &key);

    Q_INVOKABLE QVariantMap firstTransitLeg() const;

    // mode: DRIVE | WALK | BICYCLE | TRANSIT
    Q_INVOKABLE void plan(double fromLat, double fromLon, double toLat, double toLon, const QString &mode);
    Q_INVOKABLE void changeMode(double fromLat, double fromLon, const QString &mode);
    Q_INVOKABLE void clear();
    // Car route preferences, kind = "tolls" | "highways" | "ferries" | "unpaved".
    // Stored in QSettings "routing/avoid_<kind>" (default false).
    Q_INVOKABLE bool avoid(const QString &kind) const;
    // Returns true if the value changed.
    Q_INVOKABLE bool setAvoid(const QString &kind, bool on);
    // Hungarian county e-vignettes: with vignettesOnly() car routes use only the motorways
    // of the counties set here ("routing/vignettesOnly", "routing/vignettes").
    Q_INVOKABLE bool vignettesOnly() const;
    Q_INVOKABLE void setVignettesOnly(bool on);
    Q_INVOKABLE QStringList vignetteCounties() const;      // all there are
    Q_INVOKABLE bool hasVignette(const QString &county) const;
    Q_INVOKABLE void setVignette(const QString &county, bool on);
    // Public transport only: kind = "now" | "depart" | "arrive". Replans the
    // current route if there is one. (Driving uses TRAFFIC_UNAWARE, which
    // ignores times, so the time is not sent for the other modes.)
    Q_INVOKABLE void setTime(const QString &kind, const QDateTime &when);
    // Same destination and mode from a new position (rerouting); no UI noise.
    // headingDeg >= 0: direction of travel, so the new route continues ahead
    // instead of starting with a U-turn the driver won't make.
    // New route from here to the same destination, without a busy state or messages.
    // False = not sent (another request is still waiting for its answer).
    bool replan(double fromLat, double fromLon, double headingDeg = -1);
    // The route in use has a stretch of motorway (Valhalla's summary.has_highway).
    bool usesMotorway() const { return m_usesMotorway; }
    // Avoid motorways until another destination is planned; the saved setting stays.
    // Used from the next request on.
    void avoidMotorwaysThisTrip();
    // Changes with every newly planned destination: tells one trip from the next.
    int tripId() const { return m_tripId; }

    const QVector<QPointF> &points() const { return m_points; }      // (lon, lat)
    const QVector<double> &cumulative() const { return m_cum; }      // metres at each point
    const QVector<RouteStep> &routeSteps() const { return m_steps; }
    const SpeedLimits &speedLimits() const { return m_limits; }
    // Per segment (point i -> i+1): line colour for transit legs (invalid
    // otherwise) and whether it is a walking leg of a transit route.
    const QVector<QColor> &segmentColors() const { return m_segColor; }
    const QVector<bool> &segmentWalk() const { return m_segWalk; }
    double totalMetres() const { return m_cum.isEmpty() ? 0 : m_cum.last(); }
    int durationSecs() const { return m_durationS; }
    // Planned arrival of a public transport route, invalid otherwise.
    QDateTime arrival() const { return m_arrival; }

signals:
    void busyChanged();
    void routeChanged();
    void replanFailed();
    void baseUrlChanged();
    void transitBaseUrlChanged();
    void bkkApiKeyChanged();
    void speedLimitsChanged();
    void error(const QString &text);

private slots:
    void onReply();
    void onLimitsReply();

private:
    bool allow();
    void request(double fromLat, double fromLon, bool quiet, double headingDeg = -1);
    void send(bool quiet);
    // The route uses a motorway the driver has no vignette for: asks again with it blocked.
    // False = keep this route. *leftover: metres that could not be avoided.
    bool avoidUncovered(const QVector<QPointF> &points, const QVariantList &maneuvers, bool quiet, double *leftover);
    void requestLimits();
    void setBusy(bool busy);

    QNetworkAccessManager *m_nam;
    QPointer<QNetworkReply> m_reply;
    QPointer<QNetworkReply> m_limitsReply;
    QString m_baseUrl;
    QString m_transitBaseUrl;
    QString m_bkkApiKey;
    QElapsedTimer m_sinceRequest;
    bool m_busy;
    QString m_mode;
    double m_toLat, m_toLon;
    double m_fromLat, m_fromLon;
    double m_headingDeg;
    QString m_timeKind;
    QDateTime m_time;
    QVector<QPointF> m_points;
    QVector<double> m_cum;
    QVector<RouteStep> m_steps;
    QVector<QColor> m_segColor;
    QVector<bool> m_segWalk;
    int m_durationS;
    bool m_usesMotorway;
    bool m_tripAvoidMotorways;
    int m_tripId;
    QDateTime m_arrival;
    SpeedLimits m_limits;
    QByteArray m_shape;
    Vignettes m_vignettes;                      // loaded on first use
    std::vector<Vignettes::Point> m_blocks;     // of the request in progress
    int m_blockRounds;
    bool m_blocksFailed;
};

#endif /* ROUTECLIENT_HPP_ */
