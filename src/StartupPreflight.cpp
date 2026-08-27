#include "StartupPreflight.h"

#include <Arduino.h>

#include "BatterySafety.h"
#include "Config.h"
#include "ControlRouter.h"
#include "ModelInputReferences.h"
#include "ModelManager.h"
#include "RadioInputMap.h"
#include "RuntimeSafety.h"
#include "SharedState.h"
#include "TransportSafetyFrame.h"

namespace {

StartupPreflightSnapshot state;
uint32_t safeSinceMs = 0;
uint32_t lastUpdateMs = 0;
uint8_t configuredModelIndex = 0;
uint32_t recheckRequestedMs = 0;
bool recheckSettling = false;

// A runtime recheck is normally requested immediately before a new model or control configuration is
// published.
constexpr uint32_t RECHECK_PIPELINE_SETTLE_MS = 50;

bool routedInputIsHigh(
    const ModelConfig &model,
    const RadioControlSettings &inputMap,
    const RcChannelState &channels,
    int8_t slot,
    RadioInputFunction function
) {
    return slot >= 0 && slot < RADIO_INPUT_SLOT_COUNT &&
        ModelInputReferences_routesSlot(model, slot) &&
        inputMap.inputs[slot].function == function &&
        channels.filteredInputs[slot] >= ADC_MAX_VALUE / 2;
}

bool anyRoutedArmSwitchIsHigh(
    const ModelConfig &model,
    const RadioControlSettings &inputMap,
    const RcChannelState &channels
) {
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        if (routedInputIsHigh(
                model,
                inputMap,
                channels,
                (int8_t)slot,
                RADIO_INPUT_ARM_SWITCH
            )) return true;
    }
    return false;
}

}  // namespace

void StartupPreflight_begin() {
    state = StartupPreflightSnapshot();
    state.storageHealthy = ModelManager_isActiveModelStorageHealthy();
    safeSinceMs = 0;
    lastUpdateMs = 0;
    configuredModelIndex = 0;
    recheckRequestedMs = 0;
    recheckSettling = false;
    RuntimeSafety_setStartupInhibit(true);
    StartupPreflight_update();
}

void StartupPreflight_requireRecheck() {
    state.accepted = false;
    state.controlDataReady = false;
    state.readyToEnter = false;
    state.stableProgressPercent = 0;
    safeSinceMs = 0;
    lastUpdateMs = 0;
    configuredModelIndex = 0;
    recheckRequestedMs = millis();
    recheckSettling = true;
    RuntimeSafety_setStartupInhibit(true);
}

void StartupPreflight_update() {
    const uint32_t now = millis();
    if (recheckSettling) {
        if (now - recheckRequestedMs < RECHECK_PIPELINE_SETTLE_MS) return;
        recheckSettling = false;
    }
    if (lastUpdateMs != 0 && now - lastUpdateMs < 50) return;
    lastUpdateMs = now;
    state.storageHealthy = ModelManager_isActiveModelStorageHealthy();
    if (state.accepted) return;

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
    // An empty or steering-only model is valid. There is no throttle route to energize, so keeping the entire
    // radio locked after a factory reset only makes Channel Map look broken.
    state.modelReady =
        (validation.issues & blockingModelIssues) == 0;

    RadioControlSettings inputMap;
    RcChannelState channels;
    const bool haveInputMap =
        SharedState_getRadioControlSettings(inputMap, 0);
    const bool haveChannels =
        SharedState_getRcSnapshot(channels, 0) &&
        channels.lastUpdateMs != 0 &&
        SharedState_rcSnapshotAgeMs(channels) <= 100 &&
        // Setup publishes one provisional snapshot before the protected CRSF task's module-boot delay.
        channels.updateCount >= 2;
    state.controlDataReady = haveInputMap && haveChannels;
    if (state.controlDataReady) {
        state.throttlePercent =
            ControlRouter_buildSnapshot(model, channels)
                .throttleCalibratedPercent;
    } else state.throttlePercent = 0;
    state.throttleControlCentered =
        abs(state.throttlePercent) <= PREFLIGHT_THROTTLE_SAFE_PERCENT;
    state.throttleOutputOffsetPercent = 0;
    state.throttleOutputSafe = state.controlDataReady &&
        TransportSafetyFrame_throttleOutputsAreNeutral(
            model,
            inputMap,
            channels.channels,
            PREFLIGHT_THROTTLE_SAFE_PERCENT,
            &state.throttleOutputOffsetPercent
        );
    state.throttleSafe =
        state.throttleControlCentered && state.throttleOutputSafe;
    state.throttleHoldSwitchActive =
        haveInputMap && haveChannels && model.throttleHold.enabled &&
        routedInputIsHigh(
            model,
            inputMap,
            channels,
            model.throttleHoldControlSlot,
            RADIO_INPUT_SWITCH_2POS
        );
    state.armSwitchActive = haveInputMap && haveChannels &&
        anyRoutedArmSwitchIsHigh(model, inputMap, channels);

    const BatterySafetySnapshot battery = BatterySafety_snapshot();
    state.batteryUsbOnly = battery.identification ==
        BATTERY_IDENTIFICATION_USB_ONLY;
    state.batteryPresent = battery.sensorOk && !state.batteryUsbOnly;
    state.batteryVoltage = battery.voltage;
    state.batteryLow = battery.sensorOk &&
        (battery.level == BATTERY_ALARM_LOW ||
         battery.level == BATTERY_ALARM_CRITICAL);
    state.batteryNeedsConfiguration = battery.requiresCellSelection;

    // Battery state is warning-only for control release.

    if (
        state.modelReady && state.storageHealthy &&
        state.throttleSafe && state.controlDataReady &&
        !state.throttleHoldSwitchActive &&
        !state.armSwitchActive
    ) {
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
