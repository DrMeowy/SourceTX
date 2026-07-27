#ifndef SHARED_STATE_H
#define SHARED_STATE_H

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "Types.h"

// ==========================================================
// SharedState
//
// Thread-safe bridge between:
// - Core 0 CRSF task
// - Core 1 UI/menu loop
// - System mode and configuration services
// ==========================================================

bool SharedState_begin();

// ---------------- RC CHANNELS ----------------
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

// ---------------- TELEMETRY ----------------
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

bool SharedState_getTelemetry(
    TelemetryState &out,
    TickType_t timeoutTicks = pdMS_TO_TICKS(10)
);

// ---------------- SYSTEM MODE ----------------
bool SharedState_setSystemMode(
    SystemMode mode,
    TickType_t timeoutTicks = pdMS_TO_TICKS(10)
);

SystemMode SharedState_getSystemMode();

// ---------------- MODEL CONFIG ----------------
bool SharedState_setActiveModel(
    const ModelConfig &model,
    uint8_t modelIndex,
    TickType_t timeoutTicks = pdMS_TO_TICKS(10)
);

bool SharedState_getActiveModel(
    ModelConfig &out,
    uint8_t &modelIndex,
    TickType_t timeoutTicks = pdMS_TO_TICKS(10)
);

// ---------------- GLOBAL RADIO INPUT MAP ----------------
bool SharedState_setRadioControlSettings(
    const RadioControlSettings &settings,
    TickType_t timeoutTicks = pdMS_TO_TICKS(10)
);
bool SharedState_getRadioControlSettings(
    RadioControlSettings &out,
    TickType_t timeoutTicks = pdMS_TO_TICKS(10)
);

// ---------------- DEFAULTS ----------------
StickCalibration SharedState_defaultCalibration();
ModelConfig SharedState_defaultModel();

#endif
