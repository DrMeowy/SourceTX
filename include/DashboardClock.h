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
    int8_t utcOffsetQuarterHours = 0;
};

void DashboardClock_begin();
DashboardClockSettings DashboardClock_settings();
bool DashboardClock_set(const DashboardClockSettings &settings);
bool DashboardClock_syncFromSystemTime();
const char *DashboardClock_sourceName();
// Removes the user-set clock from NVS. The build timestamp becomes the clock
// source again on the next boot. Intended for the confirmed factory-reset path.
bool DashboardClock_clear();
void DashboardClock_format(
    char *timeText,
    size_t timeTextSize,
    char *dateText,
    size_t dateTextSize
);

#endif
