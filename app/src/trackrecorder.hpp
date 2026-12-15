#ifndef TRACKRECORDER_HPP_
#define TRACKRECORDER_HPP_

#include <QObject>
#include <QString>
#include "trackfilter.hpp"

class Navigator;
class LocationService;

// Records GPS fixes while guidance runs and writes them as a GPX file to
// /accounts/1000/shared/documents/OpenBerryMaps/ when guidance ends.
class TrackRecorder : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(bool recording READ recording NOTIFY recordingChanged)
public:
    TrackRecorder(Navigator *nav, LocationService *loc, QObject *parent = 0);
    bool enabled() const { return m_enabled; }
    void setEnabled(bool on);
    bool recording() const { return m_recording; }
signals:
    void enabledChanged();
    void recordingChanged();
    void saved(const QString &fileName);
private slots:
    void onActiveChanged();
    void onFix();
private:
    void save();
    Navigator *m_nav;
    LocationService *m_loc;
    TrackFilter m_filter;
    bool m_enabled, m_recording;
};

#endif /* TRACKRECORDER_HPP_ */
