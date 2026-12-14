#ifndef TRACKFILTER_HPP_
#define TRACKFILTER_HPP_

#include <vector>

// Decides which GPS fixes are kept in a recorded GPX track.
class TrackFilter
{
public:
    TrackFilter(double minStepM = 5.0, double maxAccuracyM = 50.0, int maxPoints = 20000);
    void clear();
    // Returns true if the fix was kept. Rejected: accuracy < 0 or > maxAccuracyM,
    // closer than minStepM to the last kept point, or maxPoints already reached.
    bool add(double lat, double lon, double accuracyM, long long unixTime);
    int size() const { return int(m_lat.size()); }
    const double *lats() const { return m_lat.empty() ? 0 : &m_lat[0]; }
    const double *lons() const { return m_lon.empty() ? 0 : &m_lon[0]; }
    const long long *times() const { return m_time.empty() ? 0 : &m_time[0]; }
private:
    double m_minStep, m_maxAcc;
    int m_max;
    std::vector<double> m_lat, m_lon;
    std::vector<long long> m_time;
};

#endif /* TRACKFILTER_HPP_ */
