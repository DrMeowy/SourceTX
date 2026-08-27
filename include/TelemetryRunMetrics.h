#ifndef TELEMETRY_RUN_METRICS_H
#define TELEMETRY_RUN_METRICS_H

#include <stdint.h>

struct TelemetryRunMetricsState {
    bool gpsInitialized = false;
    bool launchArmed = false;
    bool launchActive = false;
    uint16_t previousSpeedDeciKph = 0;
    uint16_t maximumSpeedDeciKph = 0;
    uint32_t previousGpsTimestampMs = 0;
    uint32_t launchBaselineMs = 0;
    uint32_t launchStartedMs = 0;
    uint32_t zeroTo50Ms = 0;
    uint32_t zeroTo100Ms = 0;
    uint64_t distanceMm = 0;
};

void TelemetryRunMetrics_reset(TelemetryRunMetricsState &state);
void TelemetryRunMetrics_update(
    TelemetryRunMetricsState &state,
    uint32_t gpsTimestampMs,
    uint16_t speedDeciKph
);

#endif
