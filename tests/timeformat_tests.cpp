#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "timeformat.hpp"

#include <climits>
#include <string>

namespace {
std::string eta(int s)
{
    char buf[64];
    TimeFormat::formatEtaHu(s, buf, 64);
    return buf;
}
std::string clock(long long t, int tz)
{
    char buf[64];
    TimeFormat::formatClockHu(t, tz, buf, 64);
    return buf;
}
}

TEST_CASE("ETA in Hungarian")
{
    CHECK(eta(300) == "5 perc");
    CHECK(eta(4800) == "1 óra 20 perc");
    CHECK(eta(3600) == "1 óra");
    CHECK(eta(120) == "2 perc");
    CHECK(eta(0) == "0 perc");
    CHECK(eta(90) == "2 perc");   // rounding up
    CHECK(eta(89) == "1 perc");
    CHECK(eta(3599) == "1 óra");  // 59.98 min rounds to 60
    CHECK(eta(-1) == "ismeretlen");
    CHECK(!eta(INT_MAX).empty());
}

TEST_CASE("clock HH:MM with fixed offset")
{
    CHECK(clock(0, 0) == "00:00");
    CHECK(clock(0, 60) == "01:00");
    CHECK(clock(0, 120) == "02:00");
    CHECK(clock(23 * 3600, 120) == "01:00");  // past midnight
    CHECK(clock(-3600, 0) == "23:00");        // negative Unix time
    CHECK(clock(0, -300) == "19:00");         // UTC-5
    CHECK(clock(14 * 3600 + 35 * 60, 0) == "14:35");
    CHECK(clock(4102444800LL + 9 * 3600, 60) == "10:00");  // 2100-01-01, past 2038
}

TEST_CASE("buffer limits")
{
    char small[3] = {'x', 'x', 'x'};
    TimeFormat::formatClockHu(0, 0, small, 3);
    CHECK(std::string(small) == "00");
    TimeFormat::formatEtaHu(300, 0, 10);  // must not crash
}
