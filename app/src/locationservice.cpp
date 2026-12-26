#include "locationservice.hpp"
#include "networklocator.hpp"
#include "bpscompass.hpp"
#include "bbportlog.hpp"

#include <QtCore/qmath.h>
#include <QSettings>
#include <bb/ApplicationInfo>
#include <bb/location/PositionErrorCode>

namespace {

const int kFastIntervalMs = 1000;
const int kSlowIntervalMs = 5000;
const int kStaleMs = 15000;            // no fix for this long -> grey dot (unless stationary)
const int kNetworkFallbackMs = 60000;  // no GPS fix for this long -> ask the network
const int kAcquireGraceMs = 180000;    // keep searching this long after start when sent away
const double kMaxReliableAccuracy = 50; // metres
const double kMovingSpeed = 2.0;       // m/s: above this the GPS course is the heading
const double kMinField = 20e-6, kMaxField = 70e-6;  // tesla; Earth's field in Italy ~46 uT
const char *const kGuardCount = "location/compassUnfinishedStarts";
const char *const kGuardVersion = "location/compassGuardVersion";
const int kMaxUnfinishedStarts = 3;
const int kWarnStationary = 0x10002;   // bb::location::PositionErrorCode::WarnStationary

} // namespace

LocationService::LocationService(QObject *parent) :
    QObject(parent), m_src(0), m_compass(0), m_net(new NetworkLocator(this)),
    m_wanted(false), m_foreground(true), m_fast(false), m_running(false),
    m_hasFix(false), m_stationary(false), m_fixThisRun(false), m_goodFixThisRun(false), m_intervalPending(false),
    m_fromNetwork(false),
    m_lat(0), m_lon(0), m_accuracy(-1), m_speed(0),
    m_headingValid(false), m_heading(0), m_gpsHeading(false)
{
    m_tick.setInterval(300);   // compass refresh + staleness check
    connect(&m_tick, SIGNAL(timeout()), this, SLOT(onTick()));
    m_stopGrace.setSingleShot(true);
    connect(&m_stopGrace, SIGNAL(timeout()), this, SLOT(apply()));
    connect(m_net, SIGNAL(located(double, double, double)),
            this, SLOT(onNetworkLocated(double, double, double)));
}

LocationService::~LocationService()
{
    stop();
}

void LocationService::setWanted(bool wanted) { m_wanted = wanted; apply(); }
void LocationService::setForeground(bool fg) { m_foreground = fg; apply(); }

void LocationService::setFast(bool fast)
{
    if (fast == m_fast) return;
    m_fast = fast;
    if (!m_src) return;         // start() uses the new interval
    // Changing the interval restarts the source, and a restart may throw away the
    // satellites found so far: while searching, wait for the first good fix.
    if (m_running && !m_goodFixThisRun) {
        m_intervalPending = !m_intervalPending;     // asked back and forth: nothing to do
        return;
    }
    applyInterval();
}

void LocationService::applyInterval()
{
    m_intervalPending = false;
    if (!m_src) return;
    m_src->setUpdateInterval(m_fast ? kFastIntervalMs : kSlowIntervalMs);
    // Field test: 1 s updates while navigating are essential (40 km/h = 11 m
    // per fix); restart so the BB10 provider surely applies the interval.
    if (m_running) {
        m_src->stopUpdates();
        m_src->startUpdates();
    }
    bbportLog(QString("[gps] intervallo %1 ms").arg(m_fast ? kFastIntervalMs : kSlowIntervalMs));
}

void LocationService::applyPendingInterval()
{
    if (m_intervalPending) applyInterval();
}

bool LocationService::reliable() const
{
    if (!m_hasFix || m_fromNetwork) return false;
    if (m_accuracy < 0 || m_accuracy > kMaxReliableAccuracy) return false;
    return m_stationary || m_sinceFix.elapsed() <= kStaleMs;
}

bool LocationService::gpsFresh() const
{
    if (!m_hasFix || m_fromNetwork) return false;
    return m_stationary || m_sinceFix.elapsed() <= kNetworkFallbackMs;
}

void LocationService::setStatus(const QString &s)
{
    if (s == m_status) return;
    m_status = s;
    if (!s.isEmpty()) bbportLog("[gps] " + s);
    emit statusChanged();
}

void LocationService::apply()
{
    bool shouldRun = m_wanted && m_foreground;
    if (shouldRun) {
        m_stopGrace.stop();
        if (!m_running) start();
    } else if (m_running) {
        // Stopping before the first fix throws away the satellites found so far
        // and the next start is cold again (the screen timeout used to cut most
        // searches short): finish the search first, up to 3 minutes from start.
        qint64 searched = m_sinceStart.elapsed();
        if (m_wanted && !m_fixThisRun && searched < kAcquireGraceMs) {
            if (!m_stopGrace.isActive()) {
                m_stopGrace.start(int(kAcquireGraceMs - searched));
                bbportLog("[gps] in secondo piano: continuo la ricerca fino al primo fix");
            }
        } else {
            m_stopGrace.stop();
            stop();
        }
    }
}

void LocationService::start()
{
    bbportLog("[gps] start: createDefaultSource");
    m_src = QGeoPositionInfoSource::createDefaultSource(this);
    if (!m_src) {
        setStatus(tr("GPS unavailable (location permission?)"));
        return;
    }
    if (!m_src->property("locationServicesEnabled").toBool()) {
        setStatus(tr("Location services are disabled in your phone settings"));
        delete m_src;
        m_src = 0;
        return;
    }
    bbportLog("[gps] start: services enabled, configuring source");
    // Settings proven in BerryProbe (PROGETTO.md §17.4c).
    m_src->setPreferredPositioningMethods(QGeoPositionInfoSource::SatellitePositioningMethods);
    m_src->setProperty("provider", "gnss");
    m_src->setProperty("fixType", "gps_autonomous");
    // Keep GPS fixes coming while the screen is locked (guidance in a pocket);
    // needs the run_when_backgrounded permission. Without it BB10 pauses the
    // source ~15 s after the lock (field log 2026-12-11).
    m_src->setProperty("canRunInBackground", true);
    // No stationary detection: before the first fix it paused updates for good
    // with the phone lying still (the dot never appeared on the Q5), and
    // switching it on after the first fix (stop, set, start) left the Q10 with
    // "Lost tracking" and no further fixes, even in the foreground.
    m_fixThisRun = false;
    m_goodFixThisRun = false;
    m_intervalPending = false;
    m_src->setUpdateInterval(m_fast ? kFastIntervalMs : kSlowIntervalMs);
    connect(m_src, SIGNAL(positionUpdated(const QGeoPositionInfo &)),
            this, SLOT(onPosition(const QGeoPositionInfo &)));
    connect(m_src, SIGNAL(updateTimeout()), this, SLOT(onTimeout()));
    bbportLog("[gps] start: startUpdates");
    m_src->startUpdates();
    // QCompass::start() crashed the app on a Passport, so the compass now uses
    // the native BPS sensor service. Still started later and behind a crash
    // guard: see startSensors().
    QTimer::singleShot(2000, this, SLOT(startSensors()));
    m_running = true;
    m_stationary = false;
    m_sinceStart.start();
    m_tick.start();
    if (!m_hasFix) setStatus(tr("Searching for GPS signal…"));
    bbportLog(QString("[gps] avviato (%1 ms)").arg(m_fast ? kFastIntervalMs : kSlowIntervalMs));
    // A cold GPS fix takes minutes on the Q10: show a network position meanwhile.
    if (!gpsFresh()) {
        bbportLog("[gps] start: network locate");
        m_net->locate();
        bbportLog("[gps] start: network locate requested");
    }
}

void LocationService::startSensors()
{
    if (!m_running || m_compass) return;
    QSettings settings;
    // Runs that ended within seconds of starting the compass. One proves nothing (the
    // app may have been closed or killed for another reason), and the old yes/no guard
    // then kept the compass off for good. Several in a row do; a new version tries again.
    const QString version = bb::ApplicationInfo().version();
    if (settings.value(kGuardVersion).toString() != version) {
        settings.setValue(kGuardVersion, version);
        settings.setValue(kGuardCount, 0);
        settings.remove("location/bpsCompassCrashGuard");
    }
    const int unfinished = settings.value(kGuardCount, 0).toInt();
    if (unfinished >= kMaxUnfinishedStarts) {
        bbportLog(QString("[gps] compass disabled: %1 runs ended while starting it").arg(unfinished));
        return;
    }
    settings.setValue(kGuardCount, unfinished + 1);
    settings.sync();
    bbportLog("[gps] sensors: BPS compass start");
    m_compass = new BpsCompass(this);
    if (!m_compass->start()) {
        delete m_compass;
        m_compass = 0;
    }
    // Clear the guard only after the first readings had time to arrive.
    QTimer::singleShot(3000, this, SLOT(sensorsSurvived()));
}

void LocationService::sensorsSurvived()
{
    QSettings settings;
    if (settings.value(kGuardCount, 0).toInt() == 0) return;
    settings.setValue(kGuardCount, 0);
    settings.sync();
    bbportLog("[gps] sensors: running fine");
}

void LocationService::stop()
{
    m_tick.stop();
    if (m_src) {
        m_src->stopUpdates();
        delete m_src;
        m_src = 0;
    }
    // Sensors that ran until a normal stop did not crash: clear the guard.
    if (m_compass) sensorsSurvived();
    delete m_compass;
    m_compass = 0;
    if (m_running) bbportLog("[gps] fermato");
    m_running = false;
    setStatus(QString());
}

void LocationService::onPosition(const QGeoPositionInfo &info)
{
    if (!info.coordinate().isValid()) return;
    bool first = !m_hasFix;
    m_hasFix = true;
    m_fromNetwork = false;
    m_stationary = false;
    m_sinceFix.start();
    m_lat = info.coordinate().latitude();
    m_lon = info.coordinate().longitude();
    m_accuracy = info.hasAttribute(QGeoPositionInfo::HorizontalAccuracy)
        ? info.attribute(QGeoPositionInfo::HorizontalAccuracy) : -1;
    m_speed = info.hasAttribute(QGeoPositionInfo::GroundSpeed)
        ? info.attribute(QGeoPositionInfo::GroundSpeed) : 0;
    m_net->learn(m_lat, m_lon, m_accuracy, m_speed);   // local Wi-Fi cache
    if (m_speed > kMovingSpeed && info.hasAttribute(QGeoPositionInfo::Direction)) {
        m_heading = info.attribute(QGeoPositionInfo::Direction);
        m_headingValid = true;
        m_gpsHeading = true;
    } else {
        m_gpsHeading = false;
        updateCompassHeading();
    }
    if (!m_fixThisRun) {
        m_fixThisRun = true;
        bbportLog(QString("[gps] primo fix dopo %1 ms, precisione %2 m")
                      .arg(m_sinceStart.elapsed()).arg(m_accuracy, 0, 'f', 0));
        // Searching on only to get this fix: now it can stop.
        if (m_stopGrace.isActive()) {
            m_stopGrace.stop();
            QMetaObject::invokeMethod(this, "apply", Qt::QueuedConnection);
        }
    }
    if (!m_goodFixThisRun && m_accuracy >= 0 && m_accuracy <= kMaxReliableAccuracy) {
        m_goodFixThisRun = true;
        // Not from inside the source's own signal.
        if (m_intervalPending) QMetaObject::invokeMethod(this, "applyPendingInterval", Qt::QueuedConnection);
    }
    Q_UNUSED(first);
    setStatus(m_accuracy > kMaxReliableAccuracy ? tr("Weak GPS signal: location is approximate") : QString());
    emit updated();
}

void LocationService::onTimeout()
{
    if (!m_src) return;
    // The property is a bb::location::PositionErrorCode::Type: QVariant::toInt()
    // can't convert that registered enum and always gave 0 on the Q5, so the
    // "stationary" warning was never recognised.
    QVariant v = m_src->property("replyErrorCode");
    int code = v.canConvert<bb::location::PositionErrorCode::Type>()
        ? int(v.value<bb::location::PositionErrorCode::Type>()) : v.toInt();
    bbportLog(QString("[gps] timeout a %1 s, replyErrorCode=0x%2 %3")
                  .arg(m_sinceStart.elapsed() / 1000).arg(code, 0, 16)
                  .arg(m_src->property("replyErrStr").toString()));
    if (code == kWarnStationary) {
        // Updates paused because the phone is still: the last fix stays valid.
        m_stationary = true;
        emit updated();
        return;
    }
    if (!m_hasFix) setStatus(tr("Searching for GPS signal…"));
}

void LocationService::updateCompassHeading()
{
    if (m_gpsHeading) return;
    bool valid = false;
    if (m_compass && m_compass->hasReading()) {
        // No magnetometer reading yet: trust the calibration flag alone.
        bool fieldOk = !m_compass->hasField() ||
            (m_compass->fieldTesla() >= kMinField && m_compass->fieldTesla() <= kMaxField);
        valid = m_compass->calibrated() && fieldOk;
        if (valid) m_heading = m_compass->azimuth();
    }
    m_headingValid = valid;
}

void LocationService::onTick()
{
    // Rate-limited inside: retries every 5 minutes while the GPS has nothing.
    if (!gpsFresh()) m_net->locate();
    if (!m_hasFix) return;
    double before = m_heading;
    bool beforeValid = m_headingValid;
    bool beforeReliable = reliable();
    updateCompassHeading();
    if (!m_fromNetwork && !m_stationary && m_sinceFix.elapsed() > kStaleMs)
        setStatus(tr("Location is outdated: GPS signal lost"));
    if (m_headingValid != beforeValid || qAbs(m_heading - before) > 2.0 || reliable() != beforeReliable)
        emit updated();
}

void LocationService::onNetworkLocated(double lat, double lon, double accuracy)
{
    // A GPS fix that arrived while the request was in flight wins.
    if (!m_running || gpsFresh()) return;
    m_hasFix = true;
    m_fromNetwork = true;
    m_stationary = false;
    m_lat = lat;
    m_lon = lon;
    m_accuracy = accuracy;
    m_speed = 0;
    m_gpsHeading = false;
    updateCompassHeading();
    setStatus(tr("Approximate location (±%1 m), searching for GPS…").arg(qRound(accuracy)));
    emit updated();
}
