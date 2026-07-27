#ifndef DASHBOARD_CLOCK_H
#define DASHBOARD_CLOCK_H

#include <stddef.h>
#include <stdint.h>

struct DashboardClockSettings {
    uint16_t year = 2026;
    uint8_t month = 1;
    uint8_t day = 1;
    uint8_t hour = 0;
    uint8_t minute = 0;
};

void DashboardClock_begin();
DashboardClockSettings DashboardClock_settings();
bool DashboardClock_set(const DashboardClockSettings &settings);
void DashboardClock_format(
    char *timeText,
    size_t timeTextSize,
    char *dateText,
    size_t dateTextSize
);

#endif
