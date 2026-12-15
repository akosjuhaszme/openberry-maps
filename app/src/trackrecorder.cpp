#include "trackrecorder.hpp"
#include "navigator.hpp"
#include "locationservice.hpp"
#include "gpxwriter.hpp"
#include "bbportlog.hpp"

#include <QSettings>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <vector>

namespace { const char kDir[] = "/accounts/1000/shared/documents/OpenBerryMaps"; }

TrackRecorder::TrackRecorder(Navigator *nav, LocationService *loc, QObject *parent) :
    QObject(parent), m_nav(nav), m_loc(loc), m_enabled(false), m_recording(false)
{
    m_enabled = QSettings().value("track/record", false).toBool();
    connect(m_nav, SIGNAL(activeChanged()), this, SLOT(onActiveChanged()));
    connect(m_loc, SIGNAL(updated()), this, SLOT(onFix()));
}

void TrackRecorder::setEnabled(bool on)
{
    if (on == m_enabled) return;
    m_enabled = on;
    QSettings().setValue("track/record", on);
    emit enabledChanged();
}

void TrackRecorder::onActiveChanged()
{
    if (m_nav->active() && m_enabled && !m_recording) {
        m_filter.clear();
        m_recording = true;
        bbportLog("[track] recording started");
        emit recordingChanged();
    } else if (!m_nav->active() && m_recording) {
        m_recording = false;
        save();
        emit recordingChanged();
    }
}

void TrackRecorder::onFix()
{
    if (!m_recording || !m_loc->hasFix() || !m_loc->reliable()) return;
    m_filter.add(m_loc->latitude(), m_loc->longitude(), m_loc->accuracy(),
                 (long long)QDateTime::currentDateTimeUtc().toTime_t());
}

void TrackRecorder::save()
{
    const int n = m_filter.size();
    if (n < 2) {
        bbportLog(QString("[track] not saved: %1 points").arg(n));
        return;
    }
    const QString stamp = QDateTime::currentDateTime().toString("yyyyMMdd-HHmm");
    const QString name = "OpenBerry Maps " + stamp;
    std::vector<char> buf(1024 + n * 160);
    const int len = Gpx::writeGpxTrack(m_filter.lats(), m_filter.lons(), 0, m_filter.times(), n,
                                       name.toUtf8().constData(), &buf[0], int(buf.size()));
    if (len < 0) {
        bbportLog("[track] GPX writer failed");
        return;
    }
    QDir().mkpath(kDir);
    const QString fileName = "track-" + stamp + ".gpx";
    QFile f(QString(kDir) + "/" + fileName);
    if (!f.open(QIODevice::WriteOnly) || f.write(&buf[0], len) != len) {
        bbportLog("[track] cannot write " + f.fileName());
        return;
    }
    f.close();
    bbportLog(QString("[track] saved %1 (%2 points)").arg(f.fileName()).arg(n));
    emit saved(fileName);
}
