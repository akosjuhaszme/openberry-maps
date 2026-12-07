#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include "polyline.hpp"

#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace {

std::string encodePolyline6(const std::vector<std::pair<double, double> > &points)
{
    std::string encoded;
    int previousLatitude = 0;
    int previousLongitude = 0;
    for (std::size_t i = 0; i < points.size(); ++i) {
        const int latitude = static_cast<int>(std::round(points[i].first * 1000000));
        const int longitude = static_cast<int>(std::round(points[i].second * 1000000));
        const int deltas[] = {
            latitude - previousLatitude,
            longitude - previousLongitude
        };
        for (int j = 0; j < 2; ++j) {
            unsigned int value = deltas[j] < 0
                ? static_cast<unsigned int>((-deltas[j] << 1) - 1)
                : static_cast<unsigned int>(deltas[j] << 1);
            while (value >= 0x20) {
                encoded += static_cast<char>((0x20 | (value & 0x1f)) + 63);
                value >>= 5;
            }
            encoded += static_cast<char>(value + 63);
        }
        previousLatitude = latitude;
        previousLongitude = longitude;
    }
    return encoded;
}

} // namespace

TEST_CASE("decodes the documented Google vector at precision 6")
{
    const QVector<QPointF> points =
        polyline::decode(QByteArray("_izlhA~rlgdF_{geC~ywl@_kwzCn`{nI"), 6);

    REQUIRE(points.size() == 3);
    CHECK(points.at(0).x() == doctest::Approx(-120.2));
    CHECK(points.at(0).y() == doctest::Approx(38.5));
    CHECK(points.at(1).x() == doctest::Approx(-120.95));
    CHECK(points.at(1).y() == doctest::Approx(40.7));
    CHECK(points.at(2).x() == doctest::Approx(-126.453));
    CHECK(points.at(2).y() == doctest::Approx(43.252));
}

TEST_CASE("decodes Transitous leg geometry at precision 5")
{
    const QVector<QPointF> points =
        polyline::decode(QByteArray("_p~iF~ps|U_ulLnnqC_mqNvxq`@"), 5);

    REQUIRE(points.size() == 3);
    CHECK(points.at(0).x() == doctest::Approx(-120.2));
    CHECK(points.at(0).y() == doctest::Approx(38.5));
    CHECK(points.at(1).x() == doctest::Approx(-120.95));
    CHECK(points.at(1).y() == doctest::Approx(40.7));
    CHECK(points.at(2).x() == doctest::Approx(-126.453));
    CHECK(points.at(2).y() == doctest::Approx(43.252));
}

TEST_CASE("decodes an empty polyline")
{
    CHECK(polyline::decode(QByteArray(), 6).size() == 0);
}

TEST_CASE("round-trips coordinates including negative latitude and longitude")
{
    const std::vector<std::pair<double, double> > expected = {
        std::make_pair(-33.8688, 151.2093),
        std::make_pair(-34.5, -58.4),
        std::make_pair(0.0, 0.0)
    };
    const QVector<QPointF> points =
        polyline::decode(QByteArray(encodePolyline6(expected)), 6);

    REQUIRE(points.size() == static_cast<int>(expected.size()));
    for (std::size_t i = 0; i < expected.size(); ++i) {
        CHECK(points.at(static_cast<int>(i)).y() == doctest::Approx(expected[i].first));
        CHECK(points.at(static_cast<int>(i)).x() == doctest::Approx(expected[i].second));
    }
}
