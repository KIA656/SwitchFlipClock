#include "countdown.hpp"

#include <algorithm>

bool isLeapYear(int year) {
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

int daysInMonth(int year, int month) {
    static const int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12) {
        return 30;
    }
    if (month == 2 && isLeapYear(year)) {
        return 29;
    }
    return kDays[month - 1];
}

// Howard Hinnant's civil-from-days / days-from-civil algorithm (exact proleptic Gregorian).
int64_t daysFromCivil(int y, unsigned m, unsigned d) {
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return static_cast<int64_t>(era) * 146097 + static_cast<int64_t>(doe) - 719468;
}

int64_t civilToSeconds(const DateTime& dt) {
    const int m = std::clamp(dt.month, 1, 12);
    const int d = std::clamp(dt.day, 1, daysInMonth(dt.year, m));
    const int64_t days = daysFromCivil(dt.year, static_cast<unsigned>(m), static_cast<unsigned>(d));
    return days * 86400LL
         + static_cast<int64_t>(dt.hour) * 3600LL
         + static_cast<int64_t>(dt.minute) * 60LL
         + static_cast<int64_t>(dt.second);
}

CountdownResult computeCountdown(const DateTime& now, const DateTime& target) {
    CountdownResult res;

    const int64_t diff = civilToSeconds(target) - civilToSeconds(now);
    if (diff <= 0) {
        res.expired = true;
        return res;
    }

    res.expired = false;
    res.totalRemainingSeconds = diff;
    res.days = static_cast<int>(diff / 86400LL);
    const int64_t rem = diff % 86400LL;
    res.hours = static_cast<int>(rem / 3600LL);
    res.minutes = static_cast<int>((rem % 3600LL) / 60LL);
    res.seconds = static_cast<int>(rem % 60LL);
    return res;
}

const char* weekdayNameZh(uint32_t wday) {
    static const char* kNames[7] = {
        "星期日", "星期一", "星期二", "星期三", "星期四", "星期五", "星期六"
    };
    return kNames[wday % 7];
}
