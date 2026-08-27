#ifndef TELEMETRY_SESSION_LOGGER_H
#define TELEMETRY_SESSION_LOGGER_H

#include <Arduino.h>

struct TelemetryLogSample {
    uint32_t timestampMs = 0;
    int8_t rssi = 0;
    uint8_t linkQuality = 0;
    uint16_t receiverVoltageMv = 0;
    uint16_t speedDeciKph = 0;
    int16_t altitudeM = 0;
};

struct TelemetrySessionSnapshot {
    bool active = false;
    uint16_t sampleCount = 0;
    uint16_t capacity = 0;
    uint32_t durationSeconds = 0;
    int8_t minimumRssi = 0;
    uint8_t minimumLinkQuality = 0;
    uint16_t maximumSpeedDeciKph = 0;
    uint32_t distanceM = 0;
    bool accelerationActive = false;
    uint32_t zeroTo50Ms = 0;
    uint32_t zeroTo100Ms = 0;
};

void TelemetrySessionLogger_begin();
void TelemetrySessionLogger_update();
void TelemetrySessionLogger_reset();
TelemetrySessionSnapshot TelemetrySessionLogger_snapshot();
bool TelemetrySessionLogger_getSample(
    uint16_t chronologicalIndex,
    TelemetryLogSample &out
);

#endif
