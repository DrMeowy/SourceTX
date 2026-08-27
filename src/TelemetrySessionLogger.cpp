#include "TelemetrySessionLogger.h"

#include <esp_heap_caps.h>
#include <stdlib.h>

#include "Debug.h"
#include "RxBatteryCalibration.h"
#include "SharedState.h"
#include "TelemetryRunHistory.h"
#include "TelemetryRunMetrics.h"
#include "VoiceAudioController.h"

namespace {

constexpr uint16_t PSRAM_SAMPLE_CAPACITY = 600;
constexpr uint16_t INTERNAL_SAMPLE_CAPACITY = 120;
constexpr uint32_t SAMPLE_INTERVAL_MS = 1000;
constexpr uint32_t LIVE_POLL_INTERVAL_MS = 50;

TelemetryLogSample *samples = nullptr;
uint16_t capacity = 0;
uint16_t count = 0;
uint16_t writeIndex = 0;
uint32_t lastPollMs = 0;
uint32_t lastSampleMs = 0;
uint32_t lastTelemetrySeenMs = 0;
uint32_t sessionStartMs = 0;
int8_t minimumRssi = 0;
uint8_t minimumLq = 0;
TelemetryRunMetricsState runMetrics;
uint16_t speedRecordToBeat = 0;
bool speedRecordAnnounced = false;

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
    const uint32_t now = millis();
    if (lastPollMs != 0 && now - lastPollMs < LIVE_POLL_INTERVAL_MS) return;
    lastPollMs = now;

    TelemetryState telemetry;
    if (!SharedState_getTelemetry(telemetry, 0) || !telemetry.online) return;

    if (sessionStartMs == 0) {
        sessionStartMs = now;
        minimumRssi = telemetry.rssi;
        minimumLq = telemetry.lq;
    }
    lastTelemetrySeenMs = now;
    if (telemetry.rssi < minimumRssi) minimumRssi = telemetry.rssi;
    if (telemetry.lq < minimumLq) minimumLq = telemetry.lq;

    const bool gpsFix = telemetry.gpsSeen && telemetry.satellites > 0;
    if (gpsFix) {
        TelemetryRunMetrics_update(
            runMetrics,
            telemetry.gpsUpdateMs,
            telemetry.groundSpeedDeciKph
        );
        if (!speedRecordAnnounced && speedRecordToBeat > 0 &&
            runMetrics.maximumSpeedDeciKph > speedRecordToBeat) {
            speedRecordAnnounced = true;
            VoiceAudioController_requestPrompt(
                EMBEDDED_VOICE_NEW_SPEED_RECORD);
        }
    }

    if (samples == nullptr || capacity == 0) return;
    if (lastSampleMs != 0 && now - lastSampleMs < SAMPLE_INTERVAL_MS) return;
    lastSampleMs = now;

    TelemetryLogSample &sample = samples[writeIndex];
    sample.timestampMs = now - sessionStartMs;
    sample.rssi = telemetry.rssi;
    sample.linkQuality = telemetry.lq;
    uint32_t recordedVoltageMv = telemetry.receiverVoltageMv;
    ModelConfig model;
    uint8_t modelIndex = 1;
    if (
        telemetry.receiverBatteryValid &&
        SharedState_getActiveModel(model, modelIndex, 0)
    ) {
        recordedVoltageMv = RxBatteryCalibration::correctedMillivolts(
            recordedVoltageMv,
            model.rxBattery
        );
    }
    sample.receiverVoltageMv = telemetry.receiverBatteryValid
        ? (uint16_t)min(recordedVoltageMv, (uint32_t)UINT16_MAX)
        : 0;
    sample.speedDeciKph = gpsFix
        ? telemetry.groundSpeedDeciKph
        : 0;
    sample.altitudeM = gpsFix ? telemetry.altitudeM : 0;

    writeIndex = (writeIndex + 1) % capacity;
    if (count < capacity) count++;
}

void TelemetrySessionLogger_reset() {
    count = 0;
    writeIndex = 0;
    lastPollMs = 0;
    lastSampleMs = 0;
    lastTelemetrySeenMs = 0;
    sessionStartMs = 0;
    minimumRssi = 0;
    minimumLq = 0;
    speedRecordToBeat = TelemetryRunHistory_maximumSpeedDeciKph();
    speedRecordAnnounced = false;
    TelemetryRunMetrics_reset(runMetrics);
}

TelemetrySessionSnapshot TelemetrySessionLogger_snapshot() {
    TelemetrySessionSnapshot snapshot;
    // Mark paused only after a three-second telemetry gap.
    snapshot.active =
        sessionStartMs != 0 &&
        lastTelemetrySeenMs != 0 &&
        millis() - lastTelemetrySeenMs < SAMPLE_INTERVAL_MS * 3U;
    snapshot.sampleCount = count;
    snapshot.capacity = capacity;
    snapshot.durationSeconds = sessionStartMs == 0
        ? 0
        : (millis() - sessionStartMs) / 1000U;
    snapshot.minimumRssi = minimumRssi;
    snapshot.minimumLinkQuality = minimumLq;
    snapshot.maximumSpeedDeciKph = runMetrics.maximumSpeedDeciKph;
    snapshot.distanceM = (uint32_t)(runMetrics.distanceMm / 1000U);
    snapshot.accelerationActive = runMetrics.launchActive;
    snapshot.zeroTo50Ms = runMetrics.zeroTo50Ms;
    snapshot.zeroTo100Ms = runMetrics.zeroTo100Ms;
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
