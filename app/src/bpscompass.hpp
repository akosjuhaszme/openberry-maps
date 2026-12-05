#ifndef BPSCOMPASS_HPP_
#define BPSCOMPASS_HPP_

#include <QObject>
#include <bb/AbstractBpsEventHandler>

// Compass from the BB10 native sensor service (BPS), not QtMobility.
// QCompass::start() crashed the app on a Passport (QtSensors plugin built for
// the stock GCC toolchain vs our Clang build), so we talk to the sensor
// service directly: azimuth/pitch/roll for the heading, magnetometer to reject
// readings near magnets.
class BpsCompass : public QObject, public bb::AbstractBpsEventHandler
{
    Q_OBJECT
public:
    explicit BpsCompass(QObject *parent = 0);
    virtual ~BpsCompass();

    bool start();               // false if the device has no compass
    void stop();

    bool hasReading() const { return m_hasApr; }
    double azimuth() const { return m_azimuth; }        // degrees from north
    bool calibrated() const { return m_calibrated; }    // accuracy medium/high
    bool hasField() const { return m_hasField; }
    double fieldTesla() const { return m_field; }

    virtual void event(bps_event_t *event);

private:
    bool m_running, m_subscribed, m_magnet;
    bool m_hasApr, m_calibrated, m_hasField;
    double m_azimuth, m_field;
};

#endif /* BPSCOMPASS_HPP_ */
