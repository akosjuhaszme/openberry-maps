#ifndef TIMEFORMAT_HPP_
#define TIMEFORMAT_HPP_

// Hungarian ETA / clock text (C++03, no Qt, no exceptions, UTF-8 output).
namespace TimeFormat {

// Remaining time, rounded to the nearest minute:
// 300 -> "5 perc", 3600 -> "1 óra", 4800 -> "1 óra 20 perc", < 0 -> "ismeretlen".
void formatEtaHu(int seconds, char *out, int outLen);

// Unix time -> local "HH:MM" using a fixed UTC offset in minutes
// (UTC+1 = 60, UTC+2 = 120, UTC-5 = -300). Independent of the system time zone.
// long long so it keeps working after 2038.
void formatClockHu(long long unixTime, int tzOffsetMin, char *out, int outLen);

} // namespace TimeFormat

#endif /* TIMEFORMAT_HPP_ */
