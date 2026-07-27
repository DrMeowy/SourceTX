#include "TelemetrySessionLogger.h"

#include <esp_heap_caps.h>
#include <stdlib.h>

#include "Debug.h"
#include "SharedState.h"

namespace {

constexpr uint16_t PSRAM_SAMPLE_CAPACITY = 600;
constexpr uint16_t INTERNAL_SAMPLE_CAPACITY = 120;
constexpr uint32_t SAMPLE_INTERVAL_MS = 1000;

TelemetryLogSample *samples = nullptr;
uint16_t capacity = 0;
uint16_t count = 0;
uint16_t writeIndex = 0;
uint32_t lastSampleMs = 0;
uint32_t sessionStartMs = 0;
int8_t minimumRssi = 0;
uint8_t minimumLq = 0;
uint16_t maximumSpeed = 0;
uint32_t distanceTenthsM = 0;

}  // namespace

void TelemetrySessionLogger_begin() {
    samples = static_cast<TelemetryLogSample *>(heap_caps_malloc(
        sizeof(TelemetryLogSample) * PSRAM_SAMPLE_CAPACITY,
        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT
    ));
    if (samples != nullptr) {
        capacity = PSRAM_SAMPLE_CAPACITY;
    } else {
        samples = static_cast<TelemetryLogSample *>(malloc(
            sizeof(TelemetryLogSample) * INTERNAL_SAMPLE_CAPACITY
        ));
        capacity = samples != nullptr ? INTERNAL_SAMPLE_CAPACITY : 0;
    }
    TelemetrySessionLogger_reset();
    DEBUG_PRINTF(
        "[SYSTEM] Telemetry session log ready: %u samples\n",
        capacity
    );
}

void TelemetrySessionLogger_update() {
    if (samples == nullptr || capacity == 0) return;
    const uint32_t now = millis();
    if (lastSampleMs != 0 && now - lastSampleMs < SAMPLE_INTERVAL_MS) return;

    TelemetryState telemetry;
    if (!SharedState_getTelemetry(telemetry, 0) || !telemetry.online) return;

    if (sessionStartMs == 0) {
        sessionStartMs = now;
        minimumRssi = telemetry.rssi;
        minimumLq = telemetry.lq;
    }
    lastSampleMs = now;

    TelemetryLogSample &sample = samples[writeIndex];
    sample.timestampMs = now - sessionStartMs;
    sample.rssi = telemetry.rssi;
    sample.linkQuality = telemetry.lq;
    sample.receiverVoltageMv = (uint16_t)min(
        telemetry.receiverVoltageMv,
        (uint32_t)UINT16_MAX
    );
    sample.speedDeciKph = telemetry.gpsSeen
        ? telemetry.groundSpeedDeciKph
        : 0;
    sample.altitudeM = telemetry.gpsSeen ? telemetry.altitudeM : 0;

    writeIndex = (writeIndex + 1) % capacity;
    if (count < capacity) count++;
    if (telemetry.rssi < minimumRssi) minimumRssi = telemetry.rssi;
    if (telemetry.lq < minimumLq) minimumLq = telemetry.lq;
    if (sample.speedDeciKph > maximumSpeed) maximumSpeed = sample.speedDeciKph;

    // deci-km/h sampled once a second converts to tenths of a metre by /3.6.
    // Accumulating numerator units avoids floating point drift.
    distanceTenthsM += (sample.speedDeciKph * 10U + 18U) / 36U;
}

void TelemetrySessionLogger_reset() {
    count = 0;
    writeIndex = 0;
    lastSampleMs = 0;
    sessionStartMs = 0;
    minimumRssi = 0;
    minimumLq = 0;
    maximumSpeed = 0;
    distanceTenthsM = 0;
}

TelemetrySessionSnapshot TelemetrySessionLogger_snapshot() {
    TelemetrySessionSnapshot snapshot;
    snapshot.active = sessionStartMs != 0;
    snapshot.sampleCount = count;
    snapshot.capacity = capacity;
    snapshot.durationSeconds = sessionStartMs == 0
        ? 0
        : (millis() - sessionStartMs) / 1000U;
    snapshot.minimumRssi = minimumRssi;
    snapshot.minimumLinkQuality = minimumLq;
    snapshot.maximumSpeedDeciKph = maximumSpeed;
    snapshot.distanceM = distanceTenthsM / 10U;
    return snapshot;
}

bool TelemetrySessionLogger_getSample(
    uint16_t chronologicalIndex,
    TelemetryLogSample &out
) {
    if (samples == nullptr || chronologicalIndex >= count || capacity == 0) {
        return false;
    }
    const uint16_t oldest = count < capacity ? 0 : writeIndex;
    out = samples[(oldest + chronologicalIndex) % capacity];
    return true;
}
