#include "score-text.h"
#include <stdio.h>

namespace {
constexpr uint64_t BASE = 10;
constexpr uint8_t GROUP = 3;   // digits between two commas
constexpr int64_t MILLION = 1000000;
constexpr int64_t BILLION = 1000000000;
constexpr int64_t HUNDREDTHS = 100;     // two places after the point
constexpr int64_t TENTHS = 10;          // one place after the point
constexpr int64_t TWO_DIGITS = 10;      // below it, a unit's count has one digit before the point
constexpr int64_t THREE_DIGITS = 100;   // below it, two digits
constexpr int64_t SHORT_LIMIT = 1000;   // a count of billions this high is written in full
constexpr uint32_t MS_PER_TENTH = 100;
constexpr uint32_t MS_PER_SECOND = 1000;
constexpr uint32_t SECONDS_PER_MINUTE = 60;
}   // namespace

void writeScore(int64_t value, char (&out)[SCORE_TEXT_CHARS]) {
    uint64_t rest = value > 0 ? uint64_t(value) : 0;
    char reversed[SCORE_TEXT_CHARS] = {};
    size_t n = 0;
    uint8_t digits = 0;
    do {
        if (digits == GROUP) {
            reversed[n++] = ',';
            digits = 0;
        }
        reversed[n++] = char('0' + rest % BASE);
        rest /= BASE;
        ++digits;
    } while (rest != 0);
    for (size_t i = 0; i < n; ++i) {
        out[i] = reversed[n - 1 - i];
    }
    out[n] = '\0';
}

void writeShortScore(int64_t value, char (&out)[SCORE_TEXT_CHARS]) {
    if (value < MILLION) {
        writeScore(value, out);
        return;
    }
    const bool billions = value >= BILLION;
    const int64_t unit = billions ? BILLION : MILLION;
    const char suffix = billions ? 'B' : 'M';
    const int64_t whole = value / unit;
    if (billions && whole >= SHORT_LIMIT) {
        writeScore(value, out);
        return;
    }
    if (whole < TWO_DIGITS) {
        const int64_t part = value % unit / (unit / HUNDREDTHS);
        snprintf(out, sizeof out, "%ld.%02ld%c", long(whole), long(part), suffix);
    } else if (whole < THREE_DIGITS) {
        const int64_t part = value % unit / (unit / TENTHS);
        snprintf(out, sizeof out, "%ld.%ld%c", long(whole), long(part), suffix);
    } else {
        snprintf(out, sizeof out, "%ld%c", long(whole), suffix);
    }
}

void writeClockTime(uint32_t ms, char (&out)[CLOCK_TEXT_CHARS]) {
    const uint32_t seconds = ms / MS_PER_SECOND;
    snprintf(out, sizeof out, "%lu:%02lu.%lu",
             static_cast<unsigned long>(seconds / SECONDS_PER_MINUTE),
             static_cast<unsigned long>(seconds % SECONDS_PER_MINUTE),
             static_cast<unsigned long>(ms % MS_PER_SECOND / MS_PER_TENTH));
}
