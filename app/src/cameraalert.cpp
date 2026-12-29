#include "cameraalert.hpp"
#include "bbportlog.hpp"
#include "locationservice.hpp"
#include "navigator.hpp"
#include "routeclient.hpp"
#include "voiceguide.hpp"
#include "voiceprompt.hpp"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QSettings>
#include <QStringList>

#include <vector>

#include <bb/multimedia/SystemSound>

namespace {

const double kMinFreeSpeed = 7;         // m/s: slower without guidance may be on foot
const int kStaleMs = 10000;
const qint64 kSamePassMs = 120000;      // seen again within this: the same pass

} // namespace

CameraAlert::CameraAlert(Navigator *nav, RouteClient *route, LocationService *loc, VoiceGuide *voice, QObject *parent) :
    QObject(parent), m_nav(nav), m_route(route), m_loc(loc), m_voice(voice),
    m_enabled(QSettings().value("nav/cameraWarn", true).toBool()),
    m_camera(-1), m_announced(-1), m_lastSeen(0), m_limit(0)
{
    QFile file(QDir::currentPath() + "/app/native/assets/cameras/hu.csv");
    if (file.open(QIODevice::ReadOnly)) {
        const QByteArray data = file.readAll();
        m_cameras.load(std::string(data.constData(), data.size()));
    }
    bbportLog(QString("[camera] %1 speed cameras").arg(m_cameras.count()));
    m_stale.setSingleShot(true);
    m_stale.setInterval(kStaleMs);
    connect(&m_stale, SIGNAL(timeout()), this, SLOT(clear()));
    // Created after the navigator, so on each of these signals it has matched the position first.
    connect(m_route, SIGNAL(routeChanged()), this, SLOT(onRoute()));
    connect(m_nav, SIGNAL(activeChanged()), this, SLOT(onRoute()));
    connect(m_loc, SIGNAL(updated()), this, SLOT(onFix()));
}

void CameraAlert::setEnabled(bool on)
{
    if (on == m_enabled) return;
    m_enabled = on;
    QSettings().setValue("nav/cameraWarn", on);
    if (on) onRoute();
    else clear();
    emit enabledChanged();
}

void CameraAlert::onRoute()
{
    const QVector<QPointF> &pts = m_route->points();
    const QVector<double> &cum = m_route->cumulative();
    const int n = qMin(pts.size(), cum.size());
    if (!m_enabled || !m_nav->active() || m_route->mode() != "DRIVE" || n < 2) {
        m_cameras.setRoute(0, 0, 0, 0);
        return;
    }
    std::vector<double> lats(n), lons(n), c(n);
    for (int i = 0; i < n; ++i) { lats[i] = pts.at(i).y(); lons[i] = pts.at(i).x(); c[i] = cum.at(i); }
    m_cameras.setRoute(&lats[0], &lons[0], &c[0], n);
}

void CameraAlert::onFix()
{
    if (!m_enabled) return;
    const bool guiding = m_nav->active();
    const double speed = m_loc->speed();
    if (!m_loc->hasFix() || !m_loc->reliable() || (guiding && m_route->mode() != "DRIVE")
            || (!guiding && speed < kMinFreeSpeed)) {
        clear();
        return;
    }
    double metres = 0;
    const int camera = m_cameras.ahead(m_loc->latitude(), m_loc->longitude(),
                                       m_loc->headingValid() ? m_loc->heading() : -1, qMax(0.0, speed),
                                       m_nav->onRoute() ? m_nav->progressMetres() : -1, &metres);
    if (camera < 0) {
        clear();
        return;
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (camera != m_announced || now - m_lastSeen > kSamePassMs) announce(camera, metres);
    m_announced = camera;
    m_lastSeen = now;
    m_stale.start();
    const QString text = tr("%1 m").arg(qMax(10, qRound(metres / 10.0) * 10));
    if (camera == m_camera && text == m_distanceText) return;
    m_camera = camera;
    m_distanceText = text;
    m_limit = m_cameras.camera(camera).limit;
    emit changed();
}

void CameraAlert::clear()
{
    m_stale.stop();
    if (m_camera < 0) return;
    m_camera = -1;
    emit changed();
}

void CameraAlert::announce(int camera, double metres)
{
    bbportLog(QString("[camera] ahead in %1 m, limit %2").arg(qRound(metres)).arg(m_cameras.camera(camera).limit));
    if (!m_voice->enabled() || !m_voice->available()) {
        bb::multimedia::SystemSound::play(bb::multimedia::SystemSound::GeneralNotification);
        return;
    }
    QStringList clips;
    const std::string distance = VoicePrompt::distanceClip(metres);
    if (!distance.empty()) clips << QString::fromUtf8(distance.c_str());
    clips << "camera";
    m_voice->prompt(clips, tr("Speed camera in %1 meters.").arg(qMax(50, qRound(metres / 50.0) * 50)));
}
