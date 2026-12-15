#ifndef SPEEDLIMITS_HPP_
#define SPEEDLIMITS_HPP_

#include <vector>

// Speed limits along a route, from Valhalla /trace_attributes edges.
class SpeedLimits
{
public:
    void clear();
    // Appends the next edge along the route: its length in metres and its
    // limit in km/h (0 or negative = unknown). Edges must be added in order.
    void addEdge(double lengthM, int limitKmh);
    // Limit (km/h) at `progressM` metres from the route start; 0 = unknown,
    // also before 0 and past the end.
    int limitAt(double progressM) const;
    int edgeCount() const { return int(m_end.size()); }
    // true when the speed is clearly over the limit:
    // speedKmh > limit + max(5, limit * 0.1); false when the limit is unknown.
    static bool isOver(double speedKmh, int limitKmh);
private:
    std::vector<double> m_end;   // cumulative end metres of each edge
    std::vector<int> m_limit;
};

#endif /* SPEEDLIMITS_HPP_ */
