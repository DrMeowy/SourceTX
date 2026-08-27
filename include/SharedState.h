#ifndef SHARED_STATE_H
#define SHARED_STATE_H

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "Types.h"

// Thread-safe bridge between the CRSF task, UI loop, and system services.

bool SharedState_begin();

bool SharedState_setRcChannels(
    const uint16_t channels[CRSF_CHANNEL_COUNT],
    const int rawInputs[RADIO_INPUT_SLOT_COUNT],
    const int filteredInputs[RADIO_INPUT_SLOT_COUNT],
    TickType_t timeoutTicks = 0
);

bool SharedState_getRcSnapshot(
    RcChannelState &out,
    TickType_t timeoutTicks = pdMS_TO_TICKS(10)
);

// Returns UINT32_MAX before the first channel publication.
uint32_t SharedState_rcSnapshotAgeMs(const RcChannelState &snapshot);

void SharedState_resetRcTimingDiagnostics();
void SharedState_pauseRcTimingDiagnostics();
void SharedState_clearRcDiagnosticCounters();

bool SharedState_updateLinkTelemetry(
    int8_t rssi1,
    int8_t rssi2,
    uint8_t linkQuality,
    int8_t snr,
    uint8_t activeAntenna,
    uint8_t rfMode,
    uint8_t txPowerIndex,
    uint16_t txPowerMw,
    int8_t downlinkRssi,
    uint8_t downlinkLinkQuality,
    int8_t downlinkSnr,
    TickType_t timeoutTicks = 0
);

bool SharedState_updateCrsfModuleStatus(
    uint8_t flags,
    uint8_t packetsBad,
    uint16_t packetsGood,
    const char *message,
    TickType_t timeoutTicks = 0
);

bool SharedState_updateReceiverBatteryTelemetry(
    uint32_t voltageMv,
    uint32_t currentMa,
    uint32_t capacityMah,
    uint8_t remainingPercent,
    TickType_t timeoutTicks = 0
);

bool SharedState_updateGpsTelemetry(
    int32_t latitudeDegE7,
    int32_t longitudeDegE7,
    uint16_t groundSpeedDeciKph,
    uint16_t headingCentiDeg,
    int16_t altitudeM,
    uint8_t satellites,
    TickType_t timeoutTicks = 0
);
bool SharedState_updateVarioTelemetry(
    int16_t verticalSpeedCms,
    TickType_t timeoutTicks = 0
);
bool SharedState_updateAttitudeTelemetry(
    int16_t pitchRadX10000,
    int16_t rollRadX10000,
    int16_t yawRadX10000,
    TickType_t timeoutTicks = 0
);
bool SharedState_updateFlightModeTelemetry(
    const char *mode,
    TickType_t timeoutTicks = 0
);
bool SharedState_updateTemperatureTelemetry(
    int16_t temperatureDeciC,
    TickType_t timeoutTicks = 0
);
bool SharedState_updateRpmTelemetry(
    uint32_t motorRpm,
    TickType_t timeoutTicks = 0
);

bool SharedState_getTelemetry(
    TelemetryState &out,
    TickType_t timeoutTicks = pdMS_TO_TICKS(10)
);

bool SharedState_setSystemMode(
    SystemMode mode,
    TickType_t timeoutTicks = pdMS_TO_TICKS(10)
);

SystemMode SharedState_getSystemMode();

bool SharedState_setActiveModel(
    const ModelConfig &model,
    uint8_t modelIndex,
    TickType_t timeoutTicks = pdMS_TO_TICKS(10),
    uint32_t *publishedGeneration = nullptr
);

bool SharedState_getActiveModel(
    ModelConfig &out,
    uint8_t &modelIndex,
    TickType_t timeoutTicks = pdMS_TO_TICKS(10)
);

// Publishes the input map and model as one snapshot.
bool SharedState_setControlConfiguration(
    const ModelConfig &model,
    uint8_t modelIndex,
    const RadioControlSettings &settings,
    TickType_t timeoutTicks = pdMS_TO_TICKS(10),
    uint32_t *publishedGeneration = nullptr
);
bool SharedState_getControlConfiguration(
    ModelConfig &model,
    uint8_t &modelIndex,
    RadioControlSettings &settings,
    TickType_t timeoutTicks = pdMS_TO_TICKS(10),
    uint32_t *generation = nullptr
);

// Core 0 acknowledges each copied configuration generation.
uint32_t SharedState_controlConfigurationGeneration();
void SharedState_acknowledgeControlConfiguration(uint32_t generation);
bool SharedState_waitForControlConfigurationApplied(
    uint32_t generation,
    TickType_t timeoutTicks
);

bool SharedState_setRadioControlSettings(
    const RadioControlSettings &settings,
    TickType_t timeoutTicks = pdMS_TO_TICKS(10),
    uint32_t *publishedGeneration = nullptr
);
bool SharedState_getRadioControlSettings(
    RadioControlSettings &out,
    TickType_t timeoutTicks = pdMS_TO_TICKS(10)
);

#endif
