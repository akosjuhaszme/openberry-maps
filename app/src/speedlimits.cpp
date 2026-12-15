#include "speedlimits.hpp"
#include <algorithm>

void SpeedLimits::clear()
{
    m_end.clear();
    m_limit.clear();
}

void SpeedLimits::addEdge(double lengthM, int limitKmh)
{
    double prevEnd = m_end.empty() ? 0.0 : m_end.back();
    m_end.push_back(prevEnd + lengthM);
    m_limit.push_back(limitKmh > 0 ? limitKmh : 0);
}

int SpeedLimits::limitAt(double progressM) const
{
    if (m_end.empty() || progressM < 0.0 || progressM >= m_end.back()) {
        return 0;
    }

    std::vector<double>::const_iterator it =
        std::upper_bound(m_end.begin(), m_end.end(), progressM);
    
    if (it == m_end.end()) {
        return 0;
    }

    size_t index = std::distance(m_end.begin(), it);
    return m_limit[index];
}

bool SpeedLimits::isOver(double speedKmh, int limitKmh)
{
    if (limitKmh <= 0) {
        return false;
    }
    double tolerance = limitKmh * 0.1;
    if (tolerance < 5.0) {
        tolerance = 5.0;
    }
    return speedKmh > (double(limitKmh) + tolerance);
}
