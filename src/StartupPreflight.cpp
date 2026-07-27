#include "StartupPreflight.h"

#include <Arduino.h>

#include "BatterySafety.h"
#include "ChannelManager.h"
#include "Config.h"
#include "ControlRouter.h"
#include "InputManager.h"
#include "ModelManager.h"
#include "RadioInputMap.h"
#include "RuntimeSafety.h"
#include "SharedState.h"

namespace {

StartupPreflightSnapshot state;
uint32_t safeSinceMs = 0;
uint32_t lastUpdateMs = 0;
uint8_t configuredModelIndex = 0;

int directThrottlePercent(const ModelConfig &) {
    RadioControlSettings inputMap;
    if (!SharedState_getRadioControlSettings(inputMap, 0)) return 0;
    InputSnapshot inputs;
    InputManager_readRadioInputs(inputMap, inputs);
    const int8_t slot = RadioInputMap_findFunction(
        inputMap,
        RADIO_INPUT_THROTTLE
    );
    if (slot < 0) return 0;
    const int raw = ControlRouter_rawForFunction(
        inputs,
        inputMap,
        RADIO_INPUT_THROTTLE
    );
    const RadioInputSlotSettings &input = inputMap.inputs[slot];
    const uint16_t value = ChannelManager_adcToCrsfCalibrated(
        raw,
        input.minimum,
        input.center,
        input.maximum,
        input.deadZonePercent
    );
    if (value >= CRSF_CHANNEL_MID) {
        return (int)(((int32_t)value - CRSF_CHANNEL_MID) * 100L /
            (CRSF_CHANNEL_MAX - CRSF_CHANNEL_MID));
    }
    return (int)(-((CRSF_CHANNEL_MID - (int32_t)value) * 100L /
        (CRSF_CHANNEL_MID - CRSF_CHANNEL_MIN)));
}

bool voltageIsLow(float voltage) {
    if (voltage <= 0.0f) return false;
    return voltage < (voltage < 5.5f ? 3.50f : 7.00f);
}

}  // namespace

void StartupPreflight_begin() {
    state = StartupPreflightSnapshot();
    state.storageHealthy = ModelManager_isActiveModelStorageHealthy();
    safeSinceMs = 0;
    lastUpdateMs = 0;
    configuredModelIndex = 0;
    RuntimeSafety_setStartupInhibit(true);
    StartupPreflight_update();
}

void StartupPreflight_update() {
    if (state.accepted) return;
    const uint32_t now = millis();
    if (lastUpdateMs != 0 && now - lastUpdateMs < 50) return;
    lastUpdateMs = now;

    ModelConfig model;
    uint8_t modelIndex = 1;
    if (!SharedState_getActiveModel(model, modelIndex, 0)) return;

    if (configuredModelIndex != modelIndex) {
        configuredModelIndex = modelIndex;
        RuntimeSafety_configureThrottleHold(
            model.throttleHold.enabled,
            model.throttleHold.holdPercent
        );
        RuntimeSafety_setThrottleHoldActive(false);
    }

    const ControlRouteValidation validation =
        ControlRouter_validateModel(model);
    const uint16_t blockingModelIssues =
        CONTROL_ROUTE_CALIBRATION_INVALID |
        CONTROL_ROUTE_ENDPOINTS_INVALID |
        CONTROL_ROUTE_SOURCE_INVALID;
    state.throttleMapped = validation.throttleAssignments > 0;
    state.modelReady =
        (validation.issues & blockingModelIssues) == 0 &&
        state.throttleMapped;

    RcChannelState channels;
    if (
        SharedState_getRcSnapshot(channels, 0) &&
        channels.lastUpdateMs != 0
    ) {
        state.throttlePercent =
            ControlRouter_buildSnapshot(model, channels)
                .throttleCalibratedPercent;
    } else {
        state.throttlePercent = directThrottlePercent(model);
    }
    state.throttleSafe =
        abs(state.throttlePercent) <= PREFLIGHT_THROTTLE_SAFE_PERCENT;

    const BatterySafetySnapshot battery = BatterySafety_snapshot();
    state.batteryPresent = battery.sensorOk;
    state.batteryVoltage = battery.voltage;
    state.batteryLow = battery.sensorOk && voltageIsLow(battery.voltage);

    if (state.modelReady && state.throttleSafe) {
        if (safeSinceMs == 0) safeSinceMs = now;
        const uint32_t elapsed = now - safeSinceMs;
        state.stableProgressPercent = (uint8_t)constrain(
            (int)(elapsed * 100UL / PREFLIGHT_STABLE_TIME_MS),
            0,
            100
        );
        state.readyToEnter = elapsed >= PREFLIGHT_STABLE_TIME_MS;
        if (state.readyToEnter) {
            state.accepted = true;
            RuntimeSafety_setStartupInhibit(false);
        }
    } else {
        safeSinceMs = 0;
        state.stableProgressPercent = 0;
        state.readyToEnter = false;
    }
}

bool StartupPreflight_accept() {
    StartupPreflight_update();
    if (!state.readyToEnter) return false;
    state.accepted = true;
    RuntimeSafety_setStartupInhibit(false);
    return true;
}

bool StartupPreflight_isAccepted() {
    return state.accepted;
}

StartupPreflightSnapshot StartupPreflight_snapshot() {
    return state;
}
