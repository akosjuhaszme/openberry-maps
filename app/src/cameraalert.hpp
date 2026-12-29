#ifndef CAMERAALERT_HPP_
#define CAMERAALERT_HPP_

#include "speedcameras.hpp"

#include <QObject>
#include <QString>
#include <QTimer>

class LocationService;
class Navigator;
class RouteClient;
class VoiceGuide;

// Warns of the fixed speed cameras ahead while driving, guided or not (SpeedCameras
// decides which one). Each is announced once per pass, by voice or, without it, by a chime.
//
// The list covers Hungary only: other countries, such as Germany or Austria, forbid
// drivers to use such warnings.
class CameraAlert : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(bool ahead READ ahead NOTIFY changed)
    Q_PROPERTY(QString distanceText READ distanceText NOTIFY changed)
    Q_PROPERTY(int limit READ limit NOTIFY changed)     // km/h, 0 = unknown
public:
    CameraAlert(Navigator *nav, RouteClient *route, LocationService *loc, VoiceGuide *voice, QObject *parent = 0);

    bool enabled() const { return m_enabled; }
    void setEnabled(bool on);
    bool ahead() const { return m_camera >= 0; }
    QString distanceText() const { return m_distanceText; }
    int limit() const { return m_limit; }

signals:
    void enabledChanged();
    void changed();

private slots:
    void onRoute();
    void onFix();
    void clear();

private:
    void announce(int camera, double metres);

    Navigator *m_nav;
    RouteClient *m_route;
    LocationService *m_loc;
    VoiceGuide *m_voice;
    SpeedCameras m_cameras;
    QTimer m_stale;         // no fix for a while: the warning goes away
    bool m_enabled;
    int m_camera;           // the one shown, -1 = none
    int m_announced;        // the last one announced
    qint64 m_lastSeen;      // when that one was last ahead, ms epoch
    QString m_distanceText;
    int m_limit;
};

#endif /* CAMERAALERT_HPP_ */
