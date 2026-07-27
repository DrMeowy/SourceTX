#include "SharedState.h"
#include "Config.h"
#include "Debug.h"
#include "RadioControlSettingsStore.h"
#include "ThrottleCurveUtils.h"

// ==========================================================
// INTERNAL STATE
// ==========================================================

static SemaphoreHandle_t rcMutex = nullptr;
static SemaphoreHandle_t telemetryMutex = nullptr;
static SemaphoreHandle_t modelMutex = nullptr;
static SemaphoreHandle_t radioControlsMutex = nullptr;

static RcChannelState rcState;
static TelemetryState telemetryState;
static uint32_t systemModeValue = SYSTEM_MODE_TX;

static ModelConfig activeModel;
static uint8_t activeModelIndex = 1;
static RadioControlSettings radioControlSettings;
static uint32_t rcLockMissCount = 0;

// ==========================================================
// DEFAULTS
// ==========================================================

StickCalibration SharedState_defaultCalibration() {
    StickCalibration cal;

    cal.steering_min = 0;
    cal.steering_center = 2048;
    cal.steering_max = 4095;

    cal.throttle_min = 0;
    cal.throttle_center = 2048;
    cal.throttle_max = 4095;

    return cal;
}

ModelConfig SharedState_defaultModel() {
    ModelConfig model;

    memset(&model, 0, sizeof(ModelConfig));
    strncpy(model.name, "BASHER", sizeof(model.name) - 1);

    for (int i = 0; i < CRSF_CHANNEL_COUNT; i++) {
        model.channels[i].source = SRC_NONE;
        model.channels[i].reversed = false;
        model.channels[i].minOut = CRSF_CHANNEL_MIN;
        model.channels[i].midOut = CRSF_CHANNEL_MID;
        model.channels[i].maxOut = CRSF_CHANNEL_MAX;
        model.channels[i].trim = 0;
        model.channels[i].expo = 0;
        model.channels[i].rate = 100;
    }

    // A new transmitter has no assumed controls or receiver routing. The
    // pilot creates both explicitly in Channel Map.

    model.calibration = SharedState_defaultCalibration();
    model.steeringDeadZonePercent = 2;
    model.throttleDeadZonePercent = 2;

    model.failsafe.mode = FAILSAFE_HOLD;
    for (int i = 0; i < CRSF_CHANNEL_COUNT; i++) {
        model.failsafe.channelPercent[i] = 0;
    }
    model.throttleCurve.forward.enabled = false;
    model.throttleCurve.brakeReverse.enabled = false;
    ThrottleCurveUtils_setLinear(model.throttleCurve);
    for (uint8_t i = 0; i < MODEL_MIX_COUNT; i++) {
        model.mixes[i].enabled = false;
        model.mixes[i].source = MODEL_MIX_STEERING;
        model.mixes[i].destinationChannel = i;
        model.mixes[i].weightPercent = 0;
    }
    model.throttleHold.enabled = false;
    model.throttleHold.holdPercent = 0;
    model.steeringSpeed.enabled = false;
    model.steeringSpeed.turnPercent = 100;
    model.steeringSpeed.returnPercent = 100;
    model.timer.mode = MODEL_TIMER_COUNT_UP;
    model.timer.durationSeconds = 300;
    model.timer.throttleAutoStart = false;
    model.brakeAbs.enabled = false;
    model.brakeAbs.triggerPercent = 30;
    model.brakeAbs.releasePercent = 50;
    model.brakeAbs.pulseRateHz = 10;
    model.driveProfiles.activeProfile = 0;
    for (uint8_t i = 0; i < DRIVE_PROFILE_COUNT; i++) {
        model.driveProfiles.profiles[i].steeringRatePercent = 100;
        model.driveProfiles.profiles[i].steeringExpoPercent = 0;
        model.driveProfiles.profiles[i].throttleRatePercent = 100;
        model.driveProfiles.profiles[i].throttleExpoPercent = 0;
    }
    model.fourWheelSteer.enabled = false;
    model.fourWheelSteer.mode = FOUR_WS_COUNTER_PHASE;
    model.fourWheelSteer.frontChannel = 0;
    model.fourWheelSteer.rearChannel = 2;
    model.fourWheelSteer.rearRatePercent = 100;
    strncpy(
        model.vehicleDescription,
        "ACTIVE PROFILE",
        sizeof(model.vehicleDescription) - 1
    );
    model.timer2.mode = MODEL_TIMER_COUNT_DOWN;
    model.timer2.durationSeconds = 300;
    model.timer2.throttleAutoStart = false;
    model.imageId = MODEL_IMAGE_BUGGY;

    return model;
}

// ==========================================================
// INIT
// ==========================================================

bool SharedState_begin() {
    rcMutex = xSemaphoreCreateMutex();
    telemetryMutex = xSemaphoreCreateMutex();
    modelMutex = xSemaphoreCreateMutex();
    radioControlsMutex = xSemaphoreCreateMutex();

    if (
        rcMutex == nullptr ||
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
    rcState.lockMissCount = 0;
    rcLockMissCount = 0;

    telemetryState = TelemetryState();

    __atomic_store_n(
        &systemModeValue,
        (uint32_t)SYSTEM_MODE_TX,
        __ATOMIC_RELEASE
    );
    activeModel = SharedState_defaultModel();
    activeModelIndex = 1;
    radioControlSettings = RadioControlSettingsStore_defaults();

    DEBUG_PRINTLN("[SYSTEM] SharedState ready");
    return true;
}

// ==========================================================
// RC CHANNELS
// ==========================================================

bool SharedState_setRcChannels(
    const uint16_t channels[CRSF_CHANNEL_COUNT],
    const int rawInputs[RADIO_INPUT_SLOT_COUNT],
    const int filteredInputs[RADIO_INPUT_SLOT_COUNT],
    TickType_t timeoutTicks
) {
    if (rcMutex == nullptr) return false;

    if (xSemaphoreTake(rcMutex, timeoutTicks) != pdTRUE) {
        __atomic_add_fetch(&rcLockMissCount, 1U, __ATOMIC_RELAXED);
        return false;
    }

    memcpy(rcState.channels, channels, sizeof(uint16_t) * CRSF_CHANNEL_COUNT);
    memcpy(rcState.rawInputs, rawInputs, sizeof(rcState.rawInputs));
    memcpy(
        rcState.filteredInputs,
        filteredInputs,
        sizeof(rcState.filteredInputs)
    );
    const uint32_t now = millis();
    if (rcState.lastUpdateMs != 0) {
        const uint32_t gap = now - rcState.lastUpdateMs;
        if (gap > rcState.maxUpdateGapMs) {
            rcState.maxUpdateGapMs = gap > UINT16_MAX
                ? UINT16_MAX
                : (uint16_t)gap;
        }
    }
    rcState.lastUpdateMs = now;
    rcState.updateCount++;
    rcState.lockMissCount =
        __atomic_load_n(&rcLockMissCount, __ATOMIC_RELAXED);

    xSemaphoreGive(rcMutex);
    return true;
}

bool SharedState_getRcSnapshot(
    RcChannelState &out,
    TickType_t timeoutTicks
) {
    if (rcMutex == nullptr) return false;

    if (xSemaphoreTake(rcMutex, timeoutTicks) != pdTRUE) {
        return false;
    }

    out = rcState;

    xSemaphoreGive(rcMutex);
    return true;
}

// ==========================================================
// TELEMETRY
// ==========================================================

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

bool SharedState_getTelemetry(
    TelemetryState &out,
    TickType_t timeoutTicks
) {
    if (telemetryMutex == nullptr) return false;

    if (xSemaphoreTake(telemetryMutex, timeoutTicks) != pdTRUE) {
        return false;
    }

    telemetryState.online =
        telemetryState.lastUpdateMs > 0 &&
        ((millis() - telemetryState.lastUpdateMs) < TELEMETRY_TIMEOUT_MS);

    if (!telemetryState.online) {
        telemetryState.rssi = 0;
        telemetryState.lq = 0;
    }

    out = telemetryState;

    xSemaphoreGive(telemetryMutex);
    return true;
}

// ==========================================================
// SYSTEM MODE
// ==========================================================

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

// ==========================================================
// MODEL CONFIG
// ==========================================================

bool SharedState_setActiveModel(
    const ModelConfig &model,
    uint8_t modelIndex,
    TickType_t timeoutTicks
) {
    if (modelMutex == nullptr) return false;

    if (modelIndex < 1) modelIndex = 1;
    if (modelIndex > MODEL_COUNT_MAX) modelIndex = MODEL_COUNT_MAX;

    if (xSemaphoreTake(modelMutex, timeoutTicks) != pdTRUE) {
        return false;
    }

    activeModel = model;
    activeModelIndex = modelIndex;

    xSemaphoreGive(modelMutex);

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

bool SharedState_setRadioControlSettings(
    const RadioControlSettings &settings,
    TickType_t timeoutTicks
) {
    if (radioControlsMutex == nullptr) return false;
    if (xSemaphoreTake(radioControlsMutex, timeoutTicks) != pdTRUE) return false;
    radioControlSettings = settings;
    xSemaphoreGive(radioControlsMutex);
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
