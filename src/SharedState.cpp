#include "SharedState.h"
#include "Config.h"
#include "Debug.h"
#include "ModelDefaults.h"
#include "RadioControlSettingsStore.h"

static SemaphoreHandle_t telemetryMutex = nullptr;
static SemaphoreHandle_t modelMutex = nullptr;
static SemaphoreHandle_t radioControlsMutex = nullptr;
static portMUX_TYPE rcStateMux = portMUX_INITIALIZER_UNLOCKED;

static RcChannelState rcState;
static TelemetryState telemetryState;
static uint32_t systemModeValue = SYSTEM_MODE_TX;

static ModelConfig activeModel;
static uint8_t activeModelIndex = 1;
static RadioControlSettings radioControlSettings;
static uint32_t controlConfigurationGeneration = 1;
static uint32_t crsfAppliedConfigurationGeneration = 0;

static uint32_t advanceControlConfigurationGeneration() {
    uint32_t generation = __atomic_add_fetch(
        &controlConfigurationGeneration,
        1U,
        __ATOMIC_RELEASE
    );
    // Reserve zero as "no generation" even after a theoretical wrap.
    if (generation == 0) {
        generation = 1;
        __atomic_store_n(
            &controlConfigurationGeneration,
            generation,
            __ATOMIC_RELEASE
        );
    }
    return generation;
}

// Init

bool SharedState_begin() {
    telemetryMutex = xSemaphoreCreateMutex();
    modelMutex = xSemaphoreCreateMutex();
    radioControlsMutex = xSemaphoreCreateMutex();

    if (
        telemetryMutex == nullptr ||
        modelMutex == nullptr ||
        radioControlsMutex == nullptr
    ) {
        DEBUG_PRINTLN("[CRITICAL] Failed to allocate SharedState mutexes");
        return false;
    }

    for (int i = 0; i < CRSF_CHANNEL_COUNT; i++) {
        rcState.channels[i] = CRSF_CHANNEL_MID;
    }

    for (uint8_t i = 0; i < RADIO_INPUT_SLOT_COUNT; i++) {
        rcState.rawInputs[i] = ADC_MAX_VALUE / 2;
        rcState.filteredInputs[i] = ADC_MAX_VALUE / 2;
    }

    rcState.lastUpdateMs = 0;
    rcState.updateCount = 0;
    rcState.maxUpdateGapMs = 0;
    rcState.deadlineMissCount = 0;

    telemetryState = TelemetryState();

    __atomic_store_n(
        &systemModeValue,
        (uint32_t)SYSTEM_MODE_TX,
        __ATOMIC_RELEASE
    );
    activeModel = ModelDefaults::model();
    activeModelIndex = 1;
    radioControlSettings = RadioControlSettingsStore_defaults();
    __atomic_store_n(
        &controlConfigurationGeneration,
        1U,
        __ATOMIC_RELEASE
    );
    __atomic_store_n(
        &crsfAppliedConfigurationGeneration,
        0U,
        __ATOMIC_RELEASE
    );

    DEBUG_PRINTLN("[SYSTEM] SharedState ready");
    return true;
}

// Rc channels

bool SharedState_setRcChannels(
    const uint16_t channels[CRSF_CHANNEL_COUNT],
    const int rawInputs[RADIO_INPUT_SLOT_COUNT],
    const int filteredInputs[RADIO_INPUT_SLOT_COUNT],
    TickType_t timeoutTicks
) {
    (void)timeoutTicks;
    const uint32_t now = millis();
    // One writer and many readers share this snapshot through a spinlock.
    portENTER_CRITICAL(&rcStateMux);

    memcpy(rcState.channels, channels, sizeof(uint16_t) * CRSF_CHANNEL_COUNT);
    memcpy(rcState.rawInputs, rawInputs, sizeof(rcState.rawInputs));
    memcpy(
        rcState.filteredInputs,
        filteredInputs,
        sizeof(rcState.filteredInputs)
    );
    if (rcState.lastUpdateMs != 0) {
        const uint32_t gap = now - rcState.lastUpdateMs;
        if (gap > rcState.maxUpdateGapMs) {
            rcState.maxUpdateGapMs = gap > UINT16_MAX
                ? UINT16_MAX
                : (uint16_t)gap;
        }
        if (gap >= CRSF_SEND_PERIOD_MS * 2U) {
            rcState.deadlineMissCount +=
                gap / CRSF_SEND_PERIOD_MS - 1U;
        }
    }
    rcState.lastUpdateMs = now;
    rcState.updateCount++;

    portEXIT_CRITICAL(&rcStateMux);
    return true;
}

bool SharedState_getRcSnapshot(
    RcChannelState &out,
    TickType_t timeoutTicks
) {
    (void)timeoutTicks;
    portENTER_CRITICAL(&rcStateMux);
    out = rcState;
    portEXIT_CRITICAL(&rcStateMux);
    return true;
}

uint32_t SharedState_rcSnapshotAgeMs(const RcChannelState &snapshot) {
    if (snapshot.lastUpdateMs == 0) return UINT32_MAX;
    return millis() - snapshot.lastUpdateMs;
}

void SharedState_resetRcTimingDiagnostics() {
    portENTER_CRITICAL(&rcStateMux);
    rcState.lastUpdateMs = 0;
    rcState.updateCount = 0;
    rcState.maxUpdateGapMs = 0;
    rcState.deadlineMissCount = 0;
    portEXIT_CRITICAL(&rcStateMux);
}

void SharedState_pauseRcTimingDiagnostics() {
    portENTER_CRITICAL(&rcStateMux);
    rcState.lastUpdateMs = 0;
    portEXIT_CRITICAL(&rcStateMux);
}

void SharedState_clearRcDiagnosticCounters() {
    portENTER_CRITICAL(&rcStateMux);
    rcState.updateCount = 0;
    rcState.maxUpdateGapMs = 0;
    rcState.deadlineMissCount = 0;
    portEXIT_CRITICAL(&rcStateMux);
}

// Telemetry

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
    TickType_t timeoutTicks
) {
    if (telemetryMutex == nullptr) return false;

    if (xSemaphoreTake(telemetryMutex, timeoutTicks) != pdTRUE) {
        return false;
    }

    telemetryState.rssi = rssi1;
    telemetryState.rssi2 = rssi2;
    telemetryState.lq = linkQuality;
    telemetryState.snr = snr;
    telemetryState.activeAntenna = activeAntenna;
    telemetryState.rfMode = rfMode;
    telemetryState.txPowerIndex = txPowerIndex;
    telemetryState.txPowerMw = txPowerMw;
    telemetryState.downlinkRssi = downlinkRssi;
    telemetryState.downlinkLq = downlinkLinkQuality;
    telemetryState.downlinkSnr = downlinkSnr;
    if (!telemetryState.linkSampleSeen) {
        telemetryState.minimumRssi = rssi1;
        telemetryState.minimumLq = linkQuality;
        telemetryState.linkSampleSeen = true;
    } else {
        if (rssi1 < telemetryState.minimumRssi) {
            telemetryState.minimumRssi = rssi1;
        }
        if (linkQuality < telemetryState.minimumLq) {
            telemetryState.minimumLq = linkQuality;
        }
    }
    telemetryState.lastUpdateMs = millis();
    telemetryState.online = true;

    xSemaphoreGive(telemetryMutex);
    return true;
}

bool SharedState_updateCrsfModuleStatus(
    uint8_t flags,
    uint8_t packetsBad,
    uint16_t packetsGood,
    const char *message,
    TickType_t timeoutTicks
) {
    if (telemetryMutex == nullptr) return false;
    if (xSemaphoreTake(telemetryMutex, timeoutTicks) != pdTRUE) {
        return false;
    }

    telemetryState.moduleStatusFlags = flags;
    telemetryState.modulePacketsBad = packetsBad;
    telemetryState.modulePacketsGood = packetsGood;
    telemetryState.moduleStatus = CRSF_MODULE_STATUS_UNKNOWN;
    if ((flags & 0x08U) != 0) {
        telemetryState.moduleStatus = CRSF_MODULE_STATUS_ARMED;
    } else if ((flags & 0x04U) != 0) {
        telemetryState.moduleStatus = CRSF_MODULE_STATUS_MODEL_MISMATCH;
    } else if ((flags & 0x01U) != 0) {
        telemetryState.moduleStatus = CRSF_MODULE_STATUS_CONNECTED;
    } else if (flags == 0) {
        telemetryState.moduleStatus = CRSF_MODULE_STATUS_DISCONNECTED;
    }
    if (message == nullptr) message = "";
    strncpy(
        telemetryState.moduleStatusMessage,
        message,
        sizeof(telemetryState.moduleStatusMessage) - 1
    );
    telemetryState.moduleStatusMessage[
        sizeof(telemetryState.moduleStatusMessage) - 1
    ] = '\0';
    telemetryState.moduleStatusUpdateMs = millis();
    telemetryState.moduleStatusSeen = true;

    xSemaphoreGive(telemetryMutex);
    return true;
}

bool SharedState_updateReceiverBatteryTelemetry(
    uint32_t voltageMv,
    uint32_t currentMa,
    uint32_t capacityMah,
    uint8_t remainingPercent,
    TickType_t timeoutTicks
) {
    if (telemetryMutex == nullptr) return false;
    if (xSemaphoreTake(telemetryMutex, timeoutTicks) != pdTRUE) return false;

    telemetryState.receiverVoltageMv = voltageMv;
    telemetryState.receiverCurrentMa = currentMa;
    telemetryState.receiverCapacityMah = capacityMah;
    telemetryState.receiverRemainingPercent = remainingPercent;
    telemetryState.receiverBatteryUpdateMs = millis();
    telemetryState.receiverBatteryValid = voltageMv > 0;

    xSemaphoreGive(telemetryMutex);
    return true;
}

bool SharedState_updateGpsTelemetry(
    int32_t latitudeDegE7,
    int32_t longitudeDegE7,
    uint16_t groundSpeedDeciKph,
    uint16_t headingCentiDeg,
    int16_t altitudeM,
    uint8_t satellites,
    TickType_t timeoutTicks
) {
    if (telemetryMutex == nullptr) return false;
    if (xSemaphoreTake(telemetryMutex, timeoutTicks) != pdTRUE) return false;
    telemetryState.gpsSeen = true;
    telemetryState.latitudeDegE7 = latitudeDegE7;
    telemetryState.longitudeDegE7 = longitudeDegE7;
    telemetryState.groundSpeedDeciKph = groundSpeedDeciKph;
    telemetryState.headingCentiDeg = headingCentiDeg;
    telemetryState.altitudeM = altitudeM;
    telemetryState.satellites = satellites;
    telemetryState.gpsUpdateMs = millis();
    xSemaphoreGive(telemetryMutex);
    return true;
}

bool SharedState_updateVarioTelemetry(
    int16_t verticalSpeedCms,
    TickType_t timeoutTicks
) {
    if (telemetryMutex == nullptr) return false;
    if (xSemaphoreTake(telemetryMutex, timeoutTicks) != pdTRUE) return false;
    telemetryState.varioSeen = true;
    telemetryState.verticalSpeedCms = verticalSpeedCms;
    telemetryState.varioUpdateMs = millis();
    xSemaphoreGive(telemetryMutex);
    return true;
}

bool SharedState_updateAttitudeTelemetry(
    int16_t pitchRadX10000,
    int16_t rollRadX10000,
    int16_t yawRadX10000,
    TickType_t timeoutTicks
) {
    if (telemetryMutex == nullptr) return false;
    if (xSemaphoreTake(telemetryMutex, timeoutTicks) != pdTRUE) return false;
    telemetryState.attitudeSeen = true;
    telemetryState.pitchRadX10000 = pitchRadX10000;
    telemetryState.rollRadX10000 = rollRadX10000;
    telemetryState.yawRadX10000 = yawRadX10000;
    telemetryState.attitudeUpdateMs = millis();
    xSemaphoreGive(telemetryMutex);
    return true;
}

bool SharedState_updateFlightModeTelemetry(
    const char *mode,
    TickType_t timeoutTicks
) {
    if (telemetryMutex == nullptr || mode == nullptr) return false;
    if (xSemaphoreTake(telemetryMutex, timeoutTicks) != pdTRUE) return false;
    telemetryState.flightModeSeen = true;
    strncpy(
        telemetryState.flightMode,
        mode,
        sizeof(telemetryState.flightMode) - 1
    );
    telemetryState.flightMode[sizeof(telemetryState.flightMode) - 1] = '\0';
    telemetryState.flightModeUpdateMs = millis();
    xSemaphoreGive(telemetryMutex);
    return true;
}

bool SharedState_updateTemperatureTelemetry(
    int16_t temperatureDeciC,
    TickType_t timeoutTicks
) {
    if (telemetryMutex == nullptr) return false;
    if (xSemaphoreTake(telemetryMutex, timeoutTicks) != pdTRUE) return false;
    telemetryState.temperatureSeen = true;
    telemetryState.temperatureDeciC = temperatureDeciC;
    telemetryState.temperatureUpdateMs = millis();
    xSemaphoreGive(telemetryMutex);
    return true;
}

bool SharedState_updateRpmTelemetry(
    uint32_t motorRpm,
    TickType_t timeoutTicks
) {
    if (telemetryMutex == nullptr) return false;
    if (xSemaphoreTake(telemetryMutex, timeoutTicks) != pdTRUE) return false;
    telemetryState.rpmSeen = true;
    telemetryState.motorRpm = motorRpm;
    telemetryState.rpmUpdateMs = millis();
    xSemaphoreGive(telemetryMutex);
    return true;
}

bool SharedState_getTelemetry(
    TelemetryState &out,
    TickType_t timeoutTicks
) {
    if (telemetryMutex == nullptr) return false;

    if (xSemaphoreTake(telemetryMutex, timeoutTicks) != pdTRUE) {
        return false;
    }

    const uint32_t now = millis();
    telemetryState.online =
        telemetryState.lastUpdateMs > 0 &&
        ((now - telemetryState.lastUpdateMs) < TELEMETRY_TIMEOUT_MS);

    if (
        telemetryState.receiverBatteryUpdateMs == 0 ||
        now - telemetryState.receiverBatteryUpdateMs >=
            RECEIVER_BATTERY_TIMEOUT_MS
    ) {
        telemetryState.receiverBatteryValid = false;
        telemetryState.receiverVoltageMv = 0;
        telemetryState.receiverCurrentMa = 0;
        telemetryState.receiverCapacityMah = 0;
        telemetryState.receiverRemainingPercent = 0;
    }

    if (
        telemetryState.gpsUpdateMs == 0 ||
        now - telemetryState.gpsUpdateMs >= GPS_TELEMETRY_TIMEOUT_MS
    ) {
        telemetryState.gpsSeen = false;
        telemetryState.latitudeDegE7 = 0;
        telemetryState.longitudeDegE7 = 0;
        telemetryState.groundSpeedDeciKph = 0;
        telemetryState.headingCentiDeg = 0;
        telemetryState.altitudeM = 0;
        telemetryState.satellites = 0;
    }

    if (
        telemetryState.varioUpdateMs == 0 ||
        now - telemetryState.varioUpdateMs >= OPTIONAL_TELEMETRY_TIMEOUT_MS
    ) {
        telemetryState.varioSeen = false;
        telemetryState.verticalSpeedCms = 0;
    }

    if (
        telemetryState.attitudeUpdateMs == 0 ||
        now - telemetryState.attitudeUpdateMs >= OPTIONAL_TELEMETRY_TIMEOUT_MS
    ) {
        telemetryState.attitudeSeen = false;
        telemetryState.pitchRadX10000 = 0;
        telemetryState.rollRadX10000 = 0;
        telemetryState.yawRadX10000 = 0;
    }

    if (
        telemetryState.flightModeUpdateMs == 0 ||
        now - telemetryState.flightModeUpdateMs >=
            OPTIONAL_TELEMETRY_TIMEOUT_MS
    ) {
        telemetryState.flightModeSeen = false;
        telemetryState.flightMode[0] = '\0';
    }

    if (
        telemetryState.temperatureUpdateMs == 0 ||
        now - telemetryState.temperatureUpdateMs >=
            OPTIONAL_TELEMETRY_TIMEOUT_MS
    ) {
        telemetryState.temperatureSeen = false;
        telemetryState.temperatureDeciC = 0;
    }

    if (
        telemetryState.rpmUpdateMs == 0 ||
        now - telemetryState.rpmUpdateMs >=
            OPTIONAL_TELEMETRY_TIMEOUT_MS
    ) {
        telemetryState.rpmSeen = false;
        telemetryState.motorRpm = 0;
    }

    if (
        telemetryState.moduleStatusUpdateMs == 0 ||
        now - telemetryState.moduleStatusUpdateMs >=
            CRSF_MODULE_STATUS_TIMEOUT_MS
    ) {
        telemetryState.moduleStatusSeen = false;
        telemetryState.moduleStatusFlags = 0;
        telemetryState.modulePacketsBad = 0;
        telemetryState.modulePacketsGood = 0;
        telemetryState.moduleStatus = CRSF_MODULE_STATUS_UNKNOWN;
        telemetryState.moduleStatusMessage[0] = '\0';
    }

    if (!telemetryState.online) {
        telemetryState.rssi = 0;
        telemetryState.lq = 0;
    }

    out = telemetryState;

    xSemaphoreGive(telemetryMutex);
    return true;
}

// System mode

bool SharedState_setSystemMode(
    SystemMode mode,
    TickType_t timeoutTicks
) {
    (void)timeoutTicks;
    __atomic_store_n(
        &systemModeValue,
        (uint32_t)mode,
        __ATOMIC_RELEASE
    );
    return true;
}

SystemMode SharedState_getSystemMode() {
    return (SystemMode)__atomic_load_n(
        &systemModeValue,
        __ATOMIC_ACQUIRE
    );
}

// Model config

bool SharedState_setActiveModel(
    const ModelConfig &model,
    uint8_t modelIndex,
    TickType_t timeoutTicks,
    uint32_t *publishedGeneration
) {
    if (modelMutex == nullptr) return false;

    if (modelIndex < 1) modelIndex = 1;
    if (modelIndex > MODEL_COUNT_MAX) modelIndex = MODEL_COUNT_MAX;

    if (xSemaphoreTake(modelMutex, timeoutTicks) != pdTRUE) {
        return false;
    }

    activeModel = model;
    activeModelIndex = modelIndex;
    const uint32_t generation = advanceControlConfigurationGeneration();

    xSemaphoreGive(modelMutex);

    if (publishedGeneration != nullptr) {
        *publishedGeneration = generation;
    }

    return true;
}

bool SharedState_getActiveModel(
    ModelConfig &out,
    uint8_t &modelIndex,
    TickType_t timeoutTicks
) {
    if (modelMutex == nullptr) return false;

    if (xSemaphoreTake(modelMutex, timeoutTicks) != pdTRUE) {
        return false;
    }

    out = activeModel;
    modelIndex = activeModelIndex;

    xSemaphoreGive(modelMutex);
    return true;
}

bool SharedState_setControlConfiguration(
    const ModelConfig &model,
    uint8_t modelIndex,
    const RadioControlSettings &settings,
    TickType_t timeoutTicks,
    uint32_t *publishedGeneration
) {
    if (modelMutex == nullptr || radioControlsMutex == nullptr) return false;
    if (modelIndex < 1) modelIndex = 1;
    if (modelIndex > MODEL_COUNT_MAX) modelIndex = MODEL_COUNT_MAX;
    if (xSemaphoreTake(modelMutex, timeoutTicks) != pdTRUE) return false;
    if (xSemaphoreTake(radioControlsMutex, timeoutTicks) != pdTRUE) {
        xSemaphoreGive(modelMutex);
        return false;
    }
    activeModel = model;
    activeModelIndex = modelIndex;
    radioControlSettings = settings;
    const uint32_t generation = advanceControlConfigurationGeneration();
    xSemaphoreGive(radioControlsMutex);
    xSemaphoreGive(modelMutex);
    if (publishedGeneration != nullptr) {
        *publishedGeneration = generation;
    }
    return true;
}

bool SharedState_getControlConfiguration(
    ModelConfig &model,
    uint8_t &modelIndex,
    RadioControlSettings &settings,
    TickType_t timeoutTicks,
    uint32_t *generation
) {
    if (modelMutex == nullptr || radioControlsMutex == nullptr) return false;
    if (xSemaphoreTake(modelMutex, timeoutTicks) != pdTRUE) return false;
    if (xSemaphoreTake(radioControlsMutex, timeoutTicks) != pdTRUE) {
        xSemaphoreGive(modelMutex);
        return false;
    }
    model = activeModel;
    modelIndex = activeModelIndex;
    settings = radioControlSettings;
    const uint32_t copiedGeneration =
        SharedState_controlConfigurationGeneration();
    xSemaphoreGive(radioControlsMutex);
    xSemaphoreGive(modelMutex);
    if (generation != nullptr) *generation = copiedGeneration;
    return true;
}

uint32_t SharedState_controlConfigurationGeneration() {
    return __atomic_load_n(
        &controlConfigurationGeneration,
        __ATOMIC_ACQUIRE
    );
}

void SharedState_acknowledgeControlConfiguration(uint32_t generation) {
    if (generation == 0) return;
    __atomic_store_n(
        &crsfAppliedConfigurationGeneration,
        generation,
        __ATOMIC_RELEASE
    );
}

bool SharedState_waitForControlConfigurationApplied(
    uint32_t generation,
    TickType_t timeoutTicks
) {
    if (generation == 0) return false;
    // Before Core 0 has consumed its first snapshot there is no running CRSF channel consumer that could use
    // stale configuration.
    if (__atomic_load_n(
            &crsfAppliedConfigurationGeneration,
            __ATOMIC_ACQUIRE
        ) == 0) return true;
    const TickType_t started = xTaskGetTickCount();
    do {
        if (__atomic_load_n(
                &crsfAppliedConfigurationGeneration,
                __ATOMIC_ACQUIRE
            ) == generation) return true;
        if (timeoutTicks == 0) break;
        vTaskDelay(1);
    } while ((TickType_t)(xTaskGetTickCount() - started) < timeoutTicks);
    return __atomic_load_n(
        &crsfAppliedConfigurationGeneration,
        __ATOMIC_ACQUIRE
    ) == generation;
}

bool SharedState_setRadioControlSettings(
    const RadioControlSettings &settings,
    TickType_t timeoutTicks,
    uint32_t *publishedGeneration
) {
    if (radioControlsMutex == nullptr) return false;
    if (xSemaphoreTake(radioControlsMutex, timeoutTicks) != pdTRUE) return false;
    radioControlSettings = settings;
    const uint32_t generation = advanceControlConfigurationGeneration();
    xSemaphoreGive(radioControlsMutex);
    if (publishedGeneration != nullptr) {
        *publishedGeneration = generation;
    }
    return true;
}

bool SharedState_getRadioControlSettings(
    RadioControlSettings &out,
    TickType_t timeoutTicks
) {
    if (radioControlsMutex == nullptr) return false;
    if (xSemaphoreTake(radioControlsMutex, timeoutTicks) != pdTRUE) return false;
    out = radioControlSettings;
    xSemaphoreGive(radioControlsMutex);
    return true;
}
