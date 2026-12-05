#include "bpscompass.hpp"
#include "bbportlog.hpp"

#include <QtCore/qmath.h>
#include <bps/bps.h>
#include <bps/sensor.h>

namespace {
const unsigned int kRateUs = 200000;   // 5 Hz is plenty for the map arrow
}

BpsCompass::BpsCompass(QObject *parent) :
    QObject(parent), m_running(false), m_subscribed(false), m_magnet(false),
    m_hasApr(false), m_calibrated(false), m_hasField(false),
    m_azimuth(0), m_field(0)
{
}

BpsCompass::~BpsCompass()
{
    stop();
}

bool BpsCompass::start()
{
    if (m_running) return true;
    if (!sensor_is_supported(SENSOR_TYPE_AZIMUTH_PITCH_ROLL)) {
        bbportLog("[compass] no azimuth sensor");
        return false;
    }
    bps_initialize();   // reference counted; Cascades already did it
    if (!m_subscribed) {
        subscribe(sensor_get_domain());
        m_subscribed = true;
    }
    sensor_set_rate(SENSOR_TYPE_AZIMUTH_PITCH_ROLL, kRateUs);
    sensor_set_skip_duplicates(SENSOR_TYPE_AZIMUTH_PITCH_ROLL, true);
    if (sensor_request_events(SENSOR_TYPE_AZIMUTH_PITCH_ROLL) != BPS_SUCCESS) {
        bbportLog("[compass] sensor_request_events(APR) failed");
        bps_shutdown();
        return false;
    }
    m_magnet = sensor_is_supported(SENSOR_TYPE_MAGNETOMETER);
    if (m_magnet) {
        sensor_set_rate(SENSOR_TYPE_MAGNETOMETER, kRateUs);
        sensor_set_skip_duplicates(SENSOR_TYPE_MAGNETOMETER, true);
        if (sensor_request_events(SENSOR_TYPE_MAGNETOMETER) != BPS_SUCCESS)
            m_magnet = false;
    }
    m_running = true;
    bbportLog(QString("[compass] started (magnetometer %1)").arg(m_magnet ? "on" : "off"));
    return true;
}

void BpsCompass::stop()
{
    if (!m_running) return;
    sensor_stop_events(SENSOR_TYPE_AZIMUTH_PITCH_ROLL);
    if (m_magnet) sensor_stop_events(SENSOR_TYPE_MAGNETOMETER);
    bps_shutdown();
    m_running = false;
    m_hasApr = m_hasField = m_calibrated = false;
}

void BpsCompass::event(bps_event_t *event)
{
    if (!m_running || bps_event_get_domain(event) != sensor_get_domain()) return;
    unsigned int code = bps_event_get_code(event);
    if (code == SENSOR_AZIMUTH_PITCH_ROLL_READING) {
        float az = 0, pitch = 0, roll = 0;
        if (sensor_event_get_apr(event, &az, &pitch, &roll) != BPS_SUCCESS) return;
        m_azimuth = az;
        sensor_accuracy_t acc = sensor_event_get_accuracy(event);
        m_calibrated = acc == SENSOR_ACCURACY_MEDIUM || acc == SENSOR_ACCURACY_HIGH;
        m_hasApr = true;
    } else if (code == SENSOR_MAGNETOMETER_READING) {
        float x = 0, y = 0, z = 0;
        if (sensor_event_get_xyz(event, &x, &y, &z) != BPS_SUCCESS) return;
        // BPS reports microtesla.
        m_field = qSqrt(double(x) * x + double(y) * y + double(z) * z) * 1e-6;
        m_hasField = true;
    }
}
