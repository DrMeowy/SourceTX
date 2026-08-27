#include "RuntimeControlManager.h"

#include <Arduino.h>
#include <stdio.h>
#include <string.h>

#include "ModelSignalProcessor.h"
#include "ModelInputReferences.h"
#include "ModelManager.h"
#include "ModelTimer.h"
#include "RadioInputMap.h"
#include "RuntimeSafety.h"
#include "SharedState.h"
#include "AxisCalibration.h"
#include "ChannelManager.h"
#include "ChannelValueUtils.h"
#include "VoiceAudioController.h"

namespace {

constexpr uint32_t POLL_MS = 20;
uint32_t lastPollMs = 0;
uint8_t observedModelIndex = 0;
int8_t observedThrottleHoldSlot = -1;
int8_t observedDriveModeSlot = -1;
int8_t observedBrakeAbsSlot = -1;
int8_t observedFourWsSlot = -1;
bool initialized = false;
bool previousHigh[RADIO_INPUT_SLOT_COUNT] = {false};
int8_t previousPosition[RADIO_INPUT_SLOT_COUNT] = {-1};
int8_t previousAnalogPercent[RADIO_INPUT_SLOT_COUNT] = {-1};
RadioInputFunction previousFunction[RADIO_INPUT_SLOT_COUNT] = {
    RADIO_INPUT_DISABLED
};
RuntimeControlNotice currentNotice;
uint32_t observedAssignmentSignature = 0;
uint32_t lastNoticeMs = 0;
bool moduleStatusObserved = false;
bool receiverLinkObserved = false;
CrsfModuleStatusState observedModuleStatus = CRSF_MODULE_STATUS_UNKNOWN;
CrsfModuleStatusState pendingModuleStatus = CRSF_MODULE_STATUS_UNKNOWN;
uint32_t pendingModuleStatusSinceMs = 0;
bool trimSavePending = false;
bool trimSaveFailureReported = false;
uint32_t trimSaveDueMs = 0;
uint8_t trimSaveModelIndex = 0;
int8_t pendingDigitalTrim[CRSF_CHANNEL_COUNT] = {0};

uint32_t assignmentSignature(const ModelConfig &model) {
    uint32_t value = 2166136261UL;
    const uint8_t *bytes = reinterpret_cast<const uint8_t *>(
        model.controlAssignments);
    for (size_t index = 0; index < sizeof(model.controlAssignments); index++) {
        value ^= bytes[index];
        value *= 16777619UL;
    }
    return value;
}

void postNotice(const char *title, const char *detail) {
    const uint32_t now = millis();
    // The local arm assignment and the module's ELRS status can arrive in the same UI cycle. Collapse that
    // duplicate toast while retaining later state transitions.
    if (
        currentNotice.active &&
        strcmp(currentNotice.title, title != nullptr ? title : "") == 0 &&
        strcmp(currentNotice.detail, detail != nullptr ? detail : "") == 0 &&
        now - lastNoticeMs < 750U
    ) return;
    currentNotice.sequence++;
    snprintf(currentNotice.title, sizeof(currentNotice.title), "%s", title);
    snprintf(currentNotice.detail, sizeof(currentNotice.detail), "%s", detail);
    currentNotice.active = true;
    lastNoticeMs = now;
}

bool persistPendingDigitalTrim() {
    if (!trimSavePending || trimSaveModelIndex == 0) return true;
    ModelConfig pendingModel;
    bool saved = ModelManager_loadModelFromStorage(
        trimSaveModelIndex,
        pendingModel
    );
    if (saved) {
        memcpy(
            pendingModel.digitalTrimPercent,
            pendingDigitalTrim,
            sizeof(pendingDigitalTrim)
        );
        saved = ModelManager_saveModelToStorage(
            trimSaveModelIndex,
            pendingModel
        );
    }
    if (saved) {
        trimSavePending = false;
        trimSaveFailureReported = false;
        trimSaveModelIndex = 0;
        return true;
    }
    trimSaveDueMs = millis() + 5000U;
    if (!trimSaveFailureReported) {
        trimSaveFailureReported = true;
        postNotice("TRIM NOT SAVED", "STORAGE RETRY PENDING");
    }
    return false;
}

void updateModuleStatusNotice(const TelemetryState &telemetry) {
    if (!telemetry.moduleStatusSeen) return;

    if (telemetry.online) receiverLinkObserved = true;

    const CrsfModuleStatusState next = telemetry.moduleStatus;
    // Module status is an explicit report from the ELRS transmitter module; it is independent of receiver link
    // statistics.

    const bool wasArmed = moduleStatusObserved &&
        observedModuleStatus == CRSF_MODULE_STATUS_ARMED;

    // Debounce arm-state changes across two module polls.
    const bool requiresConfirmation =
        next == CRSF_MODULE_STATUS_ARMED ||
        next == CRSF_MODULE_STATUS_DISCONNECTED ||
        (wasArmed && next == CRSF_MODULE_STATUS_CONNECTED);
    if (requiresConfirmation) {
        if (pendingModuleStatus != next) {
            pendingModuleStatus = next;
            pendingModuleStatusSinceMs = millis();
        }
        const uint32_t confirmMs =
            next == CRSF_MODULE_STATUS_DISCONNECTED
                ? CRSF_MODULE_STATUS_DISCONNECT_CONFIRM_MS
                : CRSF_MODULE_STATUS_ARM_CONFIRM_MS;
        if (millis() - pendingModuleStatusSinceMs < confirmMs) return;
    } else {
        pendingModuleStatus = CRSF_MODULE_STATUS_UNKNOWN;
        pendingModuleStatusSinceMs = 0;
    }

    if (!moduleStatusObserved) {
        moduleStatusObserved = true;
        observedModuleStatus = next;
        // Do not announce the normal boot state when the receiver is absent;
        // an explicit connection, mismatch, or armed report is useful.
        if (next == CRSF_MODULE_STATUS_DISCONNECTED ||
            next == CRSF_MODULE_STATUS_UNKNOWN) return;
    } else if (next == observedModuleStatus) {
        pendingModuleStatus = CRSF_MODULE_STATUS_UNKNOWN;
        pendingModuleStatusSinceMs = 0;
        return;
    } else {
        observedModuleStatus = next;
    }

    pendingModuleStatus = CRSF_MODULE_STATUS_UNKNOWN;
    pendingModuleStatusSinceMs = 0;

    switch (next) {
        case CRSF_MODULE_STATUS_CONNECTED:
            postNotice(
                wasArmed ? "VEHICLE" : "RECEIVER",
                wasArmed ? "DISARMED" : "CONNECTED"
            );
            if (!wasArmed) {
                VoiceAudioController_requestPrompt(
                    EMBEDDED_VOICE_RECEIVER_CONNECTED);
            }
            break;
        case CRSF_MODULE_STATUS_DISCONNECTED:
            if (receiverLinkObserved) {
                postNotice("RECEIVER", "DISCONNECTED");
                VoiceAudioController_requestPrompt(
                    EMBEDDED_VOICE_RECEIVER_DISCONNECTED,
                    ALERT_SEVERITY_WARNING);
            }
            break;
        case CRSF_MODULE_STATUS_MODEL_MISMATCH:
            postNotice("RECEIVER", "MODEL MISMATCH");
            break;
        case CRSF_MODULE_STATUS_ARMED:
            // Match the existing local arm-switch toast so a configured SourceTX arm input and the module-reported
            // state do not create two different visual conventions.
            postNotice("VEHICLE", "ARMED");
            VoiceAudioController_requestPrompt(
                EMBEDDED_VOICE_VEHICLE_ARMED,
                ALERT_SEVERITY_WARNING);
            break;
        default:
            break;
    }
}

int8_t threePosition(
    int value,
    const RadioInputSlotSettings &input
) {
    if (value == RADIO_INPUT_INVALID_DIGITAL_STATE) return -1;
    const int lower = (input.minimum + input.center) / 2;
    const int upper = (input.center + input.maximum) / 2;
    int8_t position = value < lower ? 0 : (value > upper ? 2 : 1);
    if (input.calibratedInverted && position != 1) position = 2 - position;
    return position;
}

int32_t calibratedAnalogControl(
    int value,
    const RadioInputSlotSettings &input
) {
    uint16_t crsf = ChannelManager_adcToCrsfCalibrated(
        value,
        input.minimum,
        input.center,
        input.maximum,
        input.deadZonePercent
    );
    crsf = AxisCalibration_applyDirection(
        crsf,
        input.calibratedInverted
    );
    return ChannelValueUtils_toSignedMeter(crsf);
}

const char *profileName(const ModelConfig &model, uint8_t profile) {
    if (profile >= DRIVE_PROFILE_COUNT ||
        model.driveProfileNames[profile][0] == '\0') return "PROFILE";
    return model.driveProfileNames[profile];
}

void selectProfile(ModelConfig &model, uint8_t modelIndex, uint8_t profile) {
    if (profile >= DRIVE_PROFILE_COUNT ||
        model.driveProfiles.activeProfile == profile) return;
    const uint8_t previous = model.driveProfiles.activeProfile;
    model.driveProfiles.activeProfile = profile;
    if (!SharedState_setActiveModel(model, modelIndex, 0)) {
        model.driveProfiles.activeProfile = previous;
        postNotice("CONTROL UPDATE", "LIVE SYNC FAILED");
        return;
    }
    ModelSignalProcessor_requestDynamicReset();
    postNotice("DRIVE MODE", profileName(model, profile));
}

bool validSlot(int8_t slot) {
    return slot >= 0 && slot < RADIO_INPUT_SLOT_COUNT;
}

void toggleThrottleHold() {
    const RuntimeSafetySnapshot safety = RuntimeSafety_snapshot();
    if (!safety.throttleHoldEnabled) {
        postNotice("THROTTLE HOLD", "DISABLED");
        return;
    }
    const bool active = RuntimeSafety_toggleThrottleHold();
    postNotice("THROTTLE HOLD", active ? "ON" : "OFF");
}

void setThrottleHold(bool active) {
    const RuntimeSafetySnapshot before = RuntimeSafety_snapshot();
    if (!before.throttleHoldEnabled || before.throttleHoldActive == active) {
        return;
    }
    RuntimeSafety_setThrottleHoldActive(active);
    postNotice("THROTTLE HOLD", active ? "ON" : "OFF");
}

void toggleBrakeAbs(ModelConfig &model, uint8_t modelIndex) {
    const bool previous = model.brakeAbs.enabled;
    model.brakeAbs.enabled = !model.brakeAbs.enabled;
    if (!SharedState_setActiveModel(model, modelIndex, 0)) {
        model.brakeAbs.enabled = previous;
        postNotice("CONTROL UPDATE", "LIVE SYNC FAILED");
        return;
    }
    postNotice("BRAKE ABS", model.brakeAbs.enabled ? "ON" : "OFF");
}

void setBrakeAbs(
    ModelConfig &model,
    uint8_t modelIndex,
    bool enabled
) {
    if (model.brakeAbs.enabled == enabled) return;
    const bool previous = model.brakeAbs.enabled;
    model.brakeAbs.enabled = enabled;
    if (!SharedState_setActiveModel(model, modelIndex, 0)) {
        model.brakeAbs.enabled = previous;
        postNotice("CONTROL UPDATE", "LIVE SYNC FAILED");
        return;
    }
    postNotice("BRAKE ABS", enabled ? "ON" : "OFF");
}

void resetFromCurrentModel(bool showNotice) {
    ModelConfig model;
    uint8_t modelIndex = 1;
    if (!SharedState_getActiveModel(model, modelIndex, 0)) return;
    RadioControlSettings settings;
    RcChannelState rc;
    if (!SharedState_getRadioControlSettings(settings, 0) ||
        !SharedState_getRcSnapshot(rc, 0)) return;

    // Save pending digital trim to its original model before switching slots.
    if (trimSavePending && trimSaveModelIndex != 0 &&
        trimSaveModelIndex != modelIndex) {
        persistPendingDigitalTrim();
    }

    observedModelIndex = modelIndex;
    observedThrottleHoldSlot = model.throttleHoldControlSlot;
    observedDriveModeSlot = model.driveModeControlSlot;
    observedBrakeAbsSlot = model.brakeAbsControlSlot;
    observedFourWsSlot = model.fourWsModeControlSlot;
    observedAssignmentSignature = assignmentSignature(model);
    RuntimeSafety_configureThrottleHold(
        model.throttleHold.enabled,
        model.throttleHold.holdPercent
    );
    RuntimeSafety_setThrottleHoldActive(false);
    ModelSignalProcessor_requestDynamicReset();
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        previousHigh[slot] = rc.filteredInputs[slot] >= ADC_MAX_VALUE / 2;
        previousPosition[slot] = threePosition(
            rc.filteredInputs[slot], settings.inputs[slot]);
        previousFunction[slot] = settings.inputs[slot].function;
        const int32_t control = calibratedAnalogControl(
            rc.filteredInputs[slot],
            settings.inputs[slot]
        );
        previousAnalogPercent[slot] = (int8_t)map(
            control, -1000, 1000, 0, 100);
    }
    initialized = true;
    if (showNotice) postNotice("DRIVE MODE", profileName(
        model,
        model.driveProfiles.activeProfile
    ));
}

void changeDigitalTrim(
    ModelConfig &model,
    uint8_t modelIndex,
    const ModelControlAssignment &assignment,
    int direction
) {
    if (assignment.targetChannel >= CRSF_CHANNEL_COUNT) return;
    if (trimSavePending && trimSaveModelIndex != 0 &&
        trimSaveModelIndex != modelIndex &&
        !persistPendingDigitalTrim()) {
        postNotice("TRIM BLOCKED", "PREVIOUS MODEL SAVE PENDING");
        return;
    }
    const int signedDirection = assignment.reversed ? -direction : direction;
    const int step = constrain((int)assignment.stepPercent, 1, 20);
    int8_t &trim = model.digitalTrimPercent[assignment.targetChannel];
    const int next = constrain((int)trim + signedDirection * step, -100, 100);
    if (next == trim) return;
    const int8_t previous = trim;
    trim = (int8_t)next;
    if (!SharedState_setActiveModel(model, modelIndex, 0)) {
        trim = previous;
        postNotice("TRIM BLOCKED", "LIVE SYNC FAILED");
        return;
    }
    trimSavePending = true;
    trimSaveFailureReported = false;
    trimSaveModelIndex = modelIndex;
    memcpy(
        pendingDigitalTrim,
        model.digitalTrimPercent,
        sizeof(pendingDigitalTrim));
    trimSaveDueMs = millis() + 1200U;
    char detail[32];
    snprintf(detail, sizeof(detail), "CH%02u  %+d%%",
        assignment.targetChannel + 1, trim);
    postNotice("DIGITAL TRIM", detail);
}

void processUniversalAssignment(
    ModelConfig &model,
    uint8_t modelIndex,
    uint8_t slot,
    RadioInputFunction function,
    bool high,
    bool rising,
    bool stateChanged,
    int8_t position
) {
    for (uint8_t index = 0;
         index < MODEL_CONTROL_ASSIGNMENT_COUNT;
         index++) {
        const ModelControlAssignment &assignment =
            model.controlAssignments[index];
        if (assignment.inputSlot != (int8_t)slot ||
            assignment.action == MODEL_CONTROL_NONE) continue;
        switch (assignment.action) {
            case MODEL_CONTROL_DIGITAL_TRIM_DECREASE:
                if (rising) changeDigitalTrim(model, modelIndex, assignment, -1);
                break;
            case MODEL_CONTROL_DIGITAL_TRIM_INCREASE:
                if (rising) changeDigitalTrim(model, modelIndex, assignment, 1);
                break;
            case MODEL_CONTROL_THROTTLE_HOLD:
                if (model.throttleHoldControlSlot == (int8_t)slot) break;
                if (function == RADIO_INPUT_BUTTON && rising) {
                    toggleThrottleHold();
                } else if (function == RADIO_INPUT_SWITCH_2POS && stateChanged) {
                    setThrottleHold(assignment.reversed ? !high : high);
                }
                break;
            case MODEL_CONTROL_BRAKE_ABS:
                if (model.brakeAbsControlSlot == (int8_t)slot) break;
                if (function == RADIO_INPUT_BUTTON && rising) {
                    toggleBrakeAbs(model, modelIndex);
                } else if (function == RADIO_INPUT_SWITCH_2POS && stateChanged) {
                    setBrakeAbs(model, modelIndex,
                        assignment.reversed ? !high : high);
                }
                break;
            case MODEL_CONTROL_DRIVE_MODE:
                if (model.driveModeControlSlot == (int8_t)slot) break;
                if (function == RADIO_INPUT_BUTTON && rising) {
                    selectProfile(model, modelIndex,
                        (model.driveProfiles.activeProfile + 1) %
                            DRIVE_PROFILE_COUNT);
                } else if (position >= 0 &&
                    (function == RADIO_INPUT_SWITCH_3POS_ANALOG ||
                     function == RADIO_INPUT_SWITCH_3POS_DIGITAL)) {
                    selectProfile(model, modelIndex, (uint8_t)position);
                }
                break;
            case MODEL_CONTROL_4WS_MODE:
                if (!model.fourWheelSteer.enabled) break;
                {
                const FourWheelSteerMode previous = model.fourWheelSteer.mode;
                if (function == RADIO_INPUT_BUTTON && rising) {
                    model.fourWheelSteer.mode = (FourWheelSteerMode)(
                        ((int)model.fourWheelSteer.mode + 1) % 4);
                } else if (position >= 0 &&
                    (function == RADIO_INPUT_SWITCH_3POS_ANALOG ||
                     function == RADIO_INPUT_SWITCH_3POS_DIGITAL)) {
                    model.fourWheelSteer.mode = (FourWheelSteerMode)position;
                } else break;
                if (!SharedState_setActiveModel(model, modelIndex, 0)) {
                    model.fourWheelSteer.mode = previous;
                    postNotice("CONTROL UPDATE", "LIVE SYNC FAILED");
                    break;
                }
                postNotice("4WS MODE",
                    model.fourWheelSteer.mode == FOUR_WS_CRAB ? "CRAB" :
                    model.fourWheelSteer.mode == FOUR_WS_FRONT_ONLY
                        ? "FRONT ONLY" :
                    model.fourWheelSteer.mode == FOUR_WS_REAR_ONLY
                        ? "REAR ONLY" : "COUNTER PHASE");
                }
                break;
            case MODEL_CONTROL_TIMER_1:
            case MODEL_CONTROL_TIMER_2:
                if (rising) ModelTimer_toggle(
                    assignment.action == MODEL_CONTROL_TIMER_1 ? 0 : 1);
                break;
            default:
                break;
        }
    }
}

void processAnalogAssignment(
    const ModelConfig &model,
    uint8_t slot,
    int filteredValue,
    const RadioInputSlotSettings &input
) {
    int32_t control = calibratedAnalogControl(filteredValue, input);
    const int currentPercent = map(control, -1000, 1000, 0, 100);
    if (previousAnalogPercent[slot] < 0) {
        previousAnalogPercent[slot] = currentPercent;
        return;
    }
    if (abs(currentPercent - previousAnalogPercent[slot]) < 2) return;
    previousAnalogPercent[slot] = currentPercent;

    for (uint8_t index = 0; index < MODEL_CONTROL_ASSIGNMENT_COUNT; index++) {
        const ModelControlAssignment &assignment = model.controlAssignments[index];
        if (assignment.inputSlot != (int8_t)slot || assignment.action == MODEL_CONTROL_NONE) continue;

        int32_t assignmentControl = assignment.reversed ? -control : control;

        char detail[32];
        switch (assignment.action) {
            case MODEL_CONTROL_RATE_DIAL: {
                uint8_t rateVal = (uint8_t)constrain(map(assignmentControl, -1000, 1000, 0, 100), 0, 100);
                snprintf(detail, sizeof(detail), "CH%u  %u%%", assignment.targetChannel + 1, (unsigned)rateVal);
                postNotice("DUAL RATE", detail);
                break;
            }
            case MODEL_CONTROL_EXPO_DIAL: {
                int8_t expoVal = (int8_t)constrain(map(assignmentControl, -1000, 1000, -100, 100), -100, 100);
                snprintf(detail, sizeof(detail), "CH%u  %+d%%", assignment.targetChannel + 1, (int)expoVal);
                postNotice("EXPO DIAL", detail);
                break;
            }
            case MODEL_CONTROL_SUBTRIM_DIAL: {
                int8_t subtrimVal = (int8_t)constrain(map(assignmentControl, -1000, 1000, -25, 25), -25, 25);
                snprintf(detail, sizeof(detail), "CH%u  %+d%%", assignment.targetChannel + 1, (int)subtrimVal);
                postNotice("SUBTRIM DIAL", detail);
                break;
            }
            case MODEL_CONTROL_BRAKE_BIAS_DIAL: {
                int8_t biasVal = (int8_t)constrain(map(assignmentControl, -1000, 1000, -100, 100), -100, 100);
                int front = 50 - (int)biasVal / 2;
                int rear = 50 + (int)biasVal / 2;
                snprintf(detail, sizeof(detail), "F %d%% / R %d%%", front, rear);
                postNotice("BRAKE BIAS", detail);
                break;
            }
            case MODEL_CONTROL_DRAG_BRAKE_DIAL: {
                uint8_t dragVal = (uint8_t)constrain(map(assignmentControl, -1000, 1000, 0, 100), 0, 100);
                snprintf(detail, sizeof(detail), "%u%%", (unsigned)dragVal);
                postNotice("DRAG BRAKE", detail);
                break;
            }
            case MODEL_CONTROL_CRUISE_SPEED_DIAL: {
                uint8_t cruiseVal = (uint8_t)constrain(map(assignmentControl, -1000, 1000, 1, 100), 1, 100);
                snprintf(detail, sizeof(detail), "%u%%", (unsigned)cruiseVal);
                postNotice("CRUISE SPEED", detail);
                break;
            }
            case MODEL_CONTROL_PUNCH_DIAL: {
                uint8_t punchVal = (uint8_t)constrain(map(assignmentControl, -1000, 1000, 0, 100), 0, 100);
                snprintf(detail, sizeof(detail), "%u%%", (unsigned)punchVal);
                postNotice("THROTTLE PUNCH", detail);
                break;
            }
            case MODEL_CONTROL_GYRO_GAIN: {
                int8_t gyroVal = (int8_t)constrain(map(assignmentControl, -1000, 1000, -100, 100), -100, 100);
                snprintf(detail, sizeof(detail), "%+d%%", (int)gyroVal);
                postNotice("GYRO GAIN", detail);
                break;
            }
            default:
                break;
        }
    }
}

}  // namespace

void RuntimeControlManager_begin() {
    currentNotice = RuntimeControlNotice();
    lastNoticeMs = 0;
    moduleStatusObserved = false;
    receiverLinkObserved = false;
    observedModuleStatus = CRSF_MODULE_STATUS_UNKNOWN;
    pendingModuleStatus = CRSF_MODULE_STATUS_UNKNOWN;
    pendingModuleStatusSinceMs = 0;
    initialized = false;
    resetFromCurrentModel(false);
}

void RuntimeControlManager_resetForModel() {
    initialized = false;
    resetFromCurrentModel(false);
}

RuntimeControlNotice RuntimeControlManager_notice() {
    return currentNotice;
}

void RuntimeControlManager_update() {
    const uint32_t now = millis();
    if (now - lastPollMs < POLL_MS) return;
    lastPollMs = now;

    ModelConfig model;
    uint8_t modelIndex = 1;
    RadioControlSettings settings;
    RcChannelState rc;
    if (!SharedState_getActiveModel(model, modelIndex, 0) ||
        !SharedState_getRadioControlSettings(settings, 0) ||
        !SharedState_getRcSnapshot(rc, 0)) return;

    TelemetryState telemetry;
    if (SharedState_getTelemetry(telemetry, 0)) {
        updateModuleStatusNotice(telemetry);
    }

    if (!initialized || modelIndex != observedModelIndex) {
        resetFromCurrentModel(false);
        return;
    }
    if (model.throttleHoldControlSlot != observedThrottleHoldSlot ||
        model.driveModeControlSlot != observedDriveModeSlot ||
        model.brakeAbsControlSlot != observedBrakeAbsSlot ||
        model.fourWsModeControlSlot != observedFourWsSlot ||
        assignmentSignature(model) != observedAssignmentSignature) {
        // Baseline new assignments before accepting edges.
        resetFromCurrentModel(false);
        return;
    }

    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        const RadioInputFunction function = settings.inputs[slot].function;
        const int value = rc.filteredInputs[slot];
        const bool high = value >= ADC_MAX_VALUE / 2;
        bool stateChanged = high != previousHigh[slot];
        if (function != previousFunction[slot]) {
            previousFunction[slot] = function;
            previousHigh[slot] = high;
            previousPosition[slot] = -1;
            stateChanged = false;
        }
        const bool rising = high && !previousHigh[slot];
        previousHigh[slot] = high;

        // Feature controls may be local-only; legacy system actions require a route.
        const bool configured = function != RADIO_INPUT_DISABLED;
        const bool routed = ModelInputReferences_routesSlot(model, slot);
        const bool assignedHold = configured &&
            model.throttleHoldControlSlot == slot;
        const bool assignedDrive = configured &&
            model.driveModeControlSlot == slot;
        const bool assignedAbs = configured && model.brakeAbsControlSlot == slot;
        const bool assignedFourWs = configured &&
            model.fourWsModeControlSlot == slot;

        // ARM SWITCH is an explicit, active-high physical role. Do not infer arming from CH5 or any other output
        // because surface models commonly use those channels for unrelated accessories.
        if (routed && function == RADIO_INPUT_ARM_SWITCH && stateChanged) {
            postNotice("VEHICLE", high ? "ARMED" : "DISARMED");
            if (high) {
                VoiceAudioController_requestPrompt(
                    EMBEDDED_VOICE_VEHICLE_ARMED,
                    ALERT_SEVERITY_WARNING);
            }
        }

        if (assignedHold) {
            if (function == RADIO_INPUT_BUTTON && rising) {
                toggleThrottleHold();
            } else if (function == RADIO_INPUT_SWITCH_2POS) {
                setThrottleHold(high);
            }
        } else if (routed && !validSlot(model.throttleHoldControlSlot) &&
            function == RADIO_INPUT_THROTTLE_HOLD_BUTTON && rising) {
            toggleThrottleHold();
        }

        if (assignedDrive) {
            if (function == RADIO_INPUT_BUTTON && rising) {
                selectProfile(
                    model,
                    modelIndex,
                    (model.driveProfiles.activeProfile + 1) %
                        DRIVE_PROFILE_COUNT
                );
            } else if (function == RADIO_INPUT_SWITCH_2POS) {
                selectProfile(model, modelIndex, high ? 1 : 0);
            } else if (
                function == RADIO_INPUT_SWITCH_3POS_ANALOG ||
                function == RADIO_INPUT_SWITCH_3POS_DIGITAL
            ) {
                const int8_t position = threePosition(
                    value, settings.inputs[slot]);
                if (position >= 0 && position != previousPosition[slot]) {
                    previousPosition[slot] = position;
                    selectProfile(model, modelIndex, (uint8_t)position);
                }
            }
        } else if (routed && !validSlot(model.driveModeControlSlot) &&
            function == RADIO_INPUT_DRIVE_MODE_BUTTON && rising) {
            selectProfile(
                model,
                modelIndex,
                (model.driveProfiles.activeProfile + 1) % DRIVE_PROFILE_COUNT
            );
        } else if (routed && !validSlot(model.driveModeControlSlot) && (
            function == RADIO_INPUT_DRIVE_MODE_3POS_ANALOG ||
            function == RADIO_INPUT_DRIVE_MODE_3POS_DIGITAL
        )) {
            const int8_t position = threePosition(
                value, settings.inputs[slot]);
            if (position >= 0 && position != previousPosition[slot]) {
                previousPosition[slot] = position;
                selectProfile(model, modelIndex, (uint8_t)position);
            }
        }

        if (assignedAbs) {
            if (function == RADIO_INPUT_BUTTON && rising) {
                toggleBrakeAbs(model, modelIndex);
            } else if (function == RADIO_INPUT_SWITCH_2POS) {
                setBrakeAbs(model, modelIndex, high);
            }
        } else if (routed && !validSlot(model.brakeAbsControlSlot) &&
            function == RADIO_INPUT_BRAKE_ABS_BUTTON && rising) {
            toggleBrakeAbs(model, modelIndex);
        }

        const int8_t assignmentPosition = threePosition(
            value, settings.inputs[slot]);
        if (assignedFourWs && model.fourWheelSteer.enabled) {
            bool changed = false;
            const FourWheelSteerMode previous = model.fourWheelSteer.mode;
            if (function == RADIO_INPUT_BUTTON && rising) {
                model.fourWheelSteer.mode = (FourWheelSteerMode)(
                    ((int)model.fourWheelSteer.mode + 1) % 4);
                changed = true;
            } else if (assignmentPosition >= 0 &&
                assignmentPosition != previousPosition[slot] &&
                (function == RADIO_INPUT_SWITCH_3POS_ANALOG ||
                 function == RADIO_INPUT_SWITCH_3POS_DIGITAL)) {
                model.fourWheelSteer.mode =
                    (FourWheelSteerMode)assignmentPosition;
                changed = true;
            }
            if (changed) {
                if (!SharedState_setActiveModel(model, modelIndex, 0)) {
                    model.fourWheelSteer.mode = previous;
                    postNotice("CONTROL UPDATE", "LIVE SYNC FAILED");
                    continue;
                }
                postNotice("4WS MODE",
                    model.fourWheelSteer.mode == FOUR_WS_CRAB ? "CRAB" :
                    model.fourWheelSteer.mode == FOUR_WS_FRONT_ONLY
                        ? "FRONT ONLY" :
                    model.fourWheelSteer.mode == FOUR_WS_REAR_ONLY
                        ? "REAR ONLY" : "COUNTER PHASE");
            }
        }
        processUniversalAssignment(
            model,
            modelIndex,
            slot,
            function,
            high,
            rising,
            stateChanged,
            assignmentPosition
        );
        processAnalogAssignment(
            model,
            slot,
            rc.filteredInputs[slot],
            settings.inputs[slot]
        );
        previousPosition[slot] = assignmentPosition;
    }

    if (trimSavePending && (int32_t)(now - trimSaveDueMs) >= 0) {
        persistPendingDigitalTrim();
    }
}
