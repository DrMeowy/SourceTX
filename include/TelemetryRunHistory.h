#ifndef TELEMETRY_RUN_HISTORY_H
#define TELEMETRY_RUN_HISTORY_H

#include <stdint.h>

#include "DashboardClock.h"

struct TelemetrySessionSnapshot;

constexpr uint8_t TELEMETRY_RUN_HISTORY_CAPACITY = 8;

struct TelemetryRunRecord {
    DashboardClockSettings dateTime;
    uint32_t durationSeconds = 0;
    int8_t minimumRssi = 0;
    uint8_t minimumLinkQuality = 0;
    uint16_t maximumSpeedDeciKph = 0;
    uint32_t distanceM = 0;
    uint32_t zeroTo50Ms = 0;
    uint32_t zeroTo100Ms = 0;
};

void TelemetryRunHistory_begin();
uint8_t TelemetryRunHistory_count();
bool TelemetryRunHistory_get(uint8_t newestFirstIndex, TelemetryRunRecord &out);
uint16_t TelemetryRunHistory_maximumSpeedDeciKph();
bool TelemetryRunHistory_archive(const TelemetrySessionSnapshot &session);
bool TelemetryRunHistory_clear();

#endif
