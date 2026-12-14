// OpenBerry Maps - Hungarian ETA formatting.
// Original version by Akos (written with M365 Copilot). This file is UTF-8.
#include "timeformat.hpp"

#include <cstddef>

namespace {

// Appends one character; never writes past outLen.
void appendChar(char *out, int outLen, int *pos, char c)
{
    if (*pos < outLen - 1) {
        out[*pos] = c;
        ++(*pos);
        out[*pos] = '\0';
    }
}

void appendText(char *out, int outLen, int *pos, const char *text)
{
    while (*text != '\0') {
        appendChar(out, outLen, pos, *text);
        ++text;
    }
}

void appendNumber(unsigned long number, char *out, int outLen, int *pos)
{
    char temp[32];
    int count = 0;
    do {
        temp[count++] = static_cast<char>('0' + number % 10);
        number /= 10;
    } while (number > 0);
    while (count > 0) {
        --count;
        appendChar(out, outLen, pos, temp[count]);
    }
}

void appendTwoDigits(int value, char *out, int outLen, int *pos)
{
    appendChar(out, outLen, pos, static_cast<char>('0' + value / 10));
    appendChar(out, outLen, pos, static_cast<char>('0' + value % 10));
}

} // namespace

namespace TimeFormat {

void formatEtaHu(int seconds, char *out, int outLen)
{
    if (out == NULL || outLen <= 0)
        return;
    out[0] = '\0';
    int pos = 0;

    if (seconds < 0) {
        appendText(out, outLen, &pos, "ismeretlen");
        return;
    }

    // Round to minutes without overflow.
    unsigned long totalMinutes = static_cast<unsigned long>(seconds) / 60UL;
    if (static_cast<unsigned long>(seconds) % 60UL >= 30UL)
        ++totalMinutes;

    const unsigned long hours = totalMinutes / 60UL;
    const unsigned long minutes = totalMinutes % 60UL;

    if (hours > 0) {
        appendNumber(hours, out, outLen, &pos);
        appendText(out, outLen, &pos, " óra");
        if (minutes > 0) {
            appendChar(out, outLen, &pos, ' ');
            appendNumber(minutes, out, outLen, &pos);
            appendText(out, outLen, &pos, " perc");
        }
    } else {
        appendNumber(minutes, out, outLen, &pos);
        appendText(out, outLen, &pos, " perc");
    }
}

void formatClockHu(long long unixTime, int tzOffsetMin, char *out, int outLen)
{
    if (out == NULL || outLen <= 0)
        return;
    out[0] = '\0';

    // Work on the remainder within one day, so unixTime + offset cannot overflow.
    const long secondsPerDay = 86400L;
    long daySeconds = static_cast<long>(unixTime % secondsPerDay);
    daySeconds += (static_cast<long>(tzOffsetMin) % 1440L) * 60L;
    daySeconds %= secondsPerDay;
    if (daySeconds < 0)
        daySeconds += secondsPerDay;

    const int hours = static_cast<int>(daySeconds / 3600L);
    const int minutes = static_cast<int>((daySeconds % 3600L) / 60L);

    int pos = 0;
    appendTwoDigits(hours, out, outLen, &pos);
    appendChar(out, outLen, &pos, ':');
    appendTwoDigits(minutes, out, outLen, &pos);
}

} // namespace TimeFormat
