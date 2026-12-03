#pragma once

#include <cstdint>
#include <string>

struct DateTime {
    int year = 2026;
    int month = 1;
    int day = 1;
    int hour = 0;
    int minute = 0;
    int second = 0;
};

struct CountdownResult {
    bool expired = false;
    int64_t totalRemainingSeconds = 0;
    int days = 0;
    int hours = 0;
    int minutes = 0;
    int seconds = 0;
};

bool isLeapYear(int year);
int daysInMonth(int year, int month);
int64_t daysFromCivil(int y, unsigned m, unsigned d);
int64_t civilToSeconds(const DateTime& dt);
CountdownResult computeCountdown(const DateTime& now, const DateTime& target);
std::string formatDateString(const DateTime& dt, int dateFormat, int lang);
std::string formatTargetDateTime(const DateTime& dt, int dateFormat, int lang);
