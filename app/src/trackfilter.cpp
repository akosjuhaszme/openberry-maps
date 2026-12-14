#include "trackfilter.hpp"
#include "gpsutils.hpp"

TrackFilter::TrackFilter(double minStepM, double maxAccuracyM, int maxPoints)
    : m_minStep(minStepM), m_maxAcc(maxAccuracyM), m_max(maxPoints)
{
}

void TrackFilter::clear()
{
    m_lat.clear();
    m_lon.clear();
    m_time.clear();
}

bool TrackFilter::add(double lat, double lon, double accuracyM, long long unixTime)
{
    if (accuracyM < 0.0 || accuracyM > m_maxAcc) {
        return false;
    }

    if (int(m_lat.size()) >= m_max) {
        return false;
    }

    if (!m_lat.empty()) {
        double dist = GpsUtils::haversineMeters(m_lat.back(), m_lon.back(), lat, lon);
        if (dist < m_minStep) {
            return false;
        }
    }

    m_lat.push_back(lat);
    m_lon.push_back(lon);
    m_time.push_back(unixTime);
    return true;
}
