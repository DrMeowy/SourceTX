#include "AdvancedSettingsEditor.h"

#include "AdvancedSettingsView.h"
#include <string.h>
#include "ModelManager.h"
#include "SharedState.h"
#include "RuntimeSafety.h"
#include "UiValueEditorView.h"
#include "UiGlobalActions.h"
#include "UiManager.h"
#include "UiCurveEditorView.h"
#include "ReceiverFailsafeSync.h"
#include "ReceiverFailsafeVerificationStore.h"
#include "ThrottleCurveUtils.h"
#include "ControlAssignment.h"
#include "UiTabbedMenuView.h"

namespace {

AdvancedSettingsEditor_NavigateFn navigateFn = nullptr;
AdvancedSettingsEditor_RedrawFn redrawFn = nullptr;
uint8_t activeModelIndex = 1;
ModelConfig workingModel;
bool workingLoaded = false;
bool workingDirty = false;
uint32_t loadedFailsafeHash = 0;
int selected = 0;
int lastAdvancedIndex = 0;
uint8_t mixIndex = 0;
AdvancedValueKind valueKind = ADV_VALUE_NONE;
uint8_t valueItemIndex = 0;
UiScreen valueReturnScreen = SCREEN_ADV_FAILSAFE;
bool editingReverseCurve = false;

void navigate(UiScreen screen) {
    if (navigateFn != nullptr) navigateFn(screen);
}

void redraw() {
    if (redrawFn != nullptr) redrawFn();
}

void loadWorkingModel() {
    uint8_t index = activeModelIndex;
    if (!SharedState_getActiveModel(workingModel, index)) {
        workingModel = ModelManager_createDefaultModel(activeModelIndex);
    }
    workingLoaded = true;
    workingDirty = false;
    loadedFailsafeHash =
        ReceiverFailsafeVerificationStore_configHash(workingModel.failsafe);
}

void commitAndReturn() {
    if (workingDirty) {
        if (!ModelManager_commitActiveModel(
                activeModelIndex,
                workingModel,
                ACTIVE_MODEL_COMMIT_REQUIRE_PREFLIGHT
            )) {
            UiManager_showRuntimeToast("SAVE FAILED", "MODEL COMMIT ERROR");
            return;
        }
        const uint32_t currentFailsafeHash =
            ReceiverFailsafeVerificationStore_configHash(
                workingModel.failsafe
            );
        if (currentFailsafeHash != loadedFailsafeHash) {
            ReceiverFailsafeVerificationStore_invalidate(activeModelIndex);
            loadedFailsafeHash = currentFailsafeHash;
        }
    }
    workingLoaded = false;
    workingDirty = false;
    navigate(SCREEN_SETTINGS_ADVANCED);
}

int failsafeCount() {
    return workingModel.failsafe.mode == FAILSAFE_CUSTOM
        ? CRSF_CHANNEL_COUNT + 2
        : 2;
}

void clampSelected(int count) {
    if (count <= 0) selected = 0;
    else if (selected < 0) selected = count - 1;
    else if (selected >= count) selected = 0;
}

void openValue(AdvancedValueKind kind, uint8_t item, UiScreen returnScreen) {
    valueKind = kind;
    valueItemIndex = item;
    valueReturnScreen = returnScreen;
    navigate(SCREEN_ADV_VALUE_EDIT);
}

void adjustValue(int direction);

ThrottleCurveSideConfig &activeCurve() {
    return editingReverseCurve
        ? workingModel.throttleCurve.brakeReverse
        : workingModel.throttleCurve.forward;
}

void adjustCurvePoint(int direction) {
    if (selected < 2 || selected > 6) return;
    const uint8_t point = (uint8_t)(selected - 2);
    ThrottleCurveSideConfig &curve = activeCurve();
    curve.points[point] =
        ThrottleCurveUtils_clampPowerPoint(
            (int)curve.points[point] + direction * 5
        );
    // Editing a point enables its curve.
    curve.enabled = true;
    workingDirty = true;
    redraw();
}

void resetLinearCurve() {
    ThrottleCurveUtils_setLinear(activeCurve());
    workingDirty = true;
    redraw();
}

void activateFailsafe(int row) {
    if (row == 0) {
        valueKind = ADV_VALUE_FAILSAFE_MODE;
        adjustValue(1);
    } else if (
        workingModel.failsafe.mode == FAILSAFE_CUSTOM &&
        row >= 1 && row <= CRSF_CHANNEL_COUNT
    ) {
        openValue(
            ADV_VALUE_FAILSAFE_CHANNEL,
            (uint8_t)(row - 1),
            SCREEN_ADV_FAILSAFE
        );
    } else if (row == failsafeCount() - 1) {
        // Receiver synchronization must operate on exactly what the page
        // displays, so publish the working profile before capability discovery.
        if (!ModelManager_commitActiveModel(
                activeModelIndex,
                workingModel,
                ACTIVE_MODEL_COMMIT_REQUIRE_PREFLIGHT
            )) {
            UiManager_showRuntimeToast("SAVE FAILED", "MODEL COMMIT ERROR");
            return;
        }
        const uint32_t currentFailsafeHash =
            ReceiverFailsafeVerificationStore_configHash(
                workingModel.failsafe
            );
        if (currentFailsafeHash != loadedFailsafeHash) {
            ReceiverFailsafeVerificationStore_invalidate(activeModelIndex);
            loadedFailsafeHash = currentFailsafeHash;
        }
        workingDirty = false;
        ReceiverFailsafeSync_open();
    }
}

void activateCurve(int row) {
    if (row == 0) {
        valueKind = ADV_VALUE_CURVE_ENABLED;
        adjustValue(1);
        redraw();
    } else if (row == 1) {
        editingReverseCurve = !editingReverseCurve;
        redraw();
    }
}

void activateThrottleHold(int row) {
    if (row == 0) {
        valueKind = ADV_VALUE_HOLD_ENABLED;
        adjustValue(1);
    } else if (row == 1) {
        openValue(
            ADV_VALUE_HOLD_CONTROL,
            0,
            SCREEN_ADV_THROTTLE_HOLD
        );
    } else if (row == 2) {
        openValue(
            ADV_VALUE_HOLD_PERCENT,
            0,
            SCREEN_ADV_THROTTLE_HOLD
        );
    } else if (row == 3) {
        RuntimeSafety_configureThrottleHold(
            workingModel.throttleHold.enabled,
            workingModel.throttleHold.holdPercent
        );
        RuntimeSafety_toggleThrottleHold();
        redraw();
    }
}

void activateSteeringSpeed(int row) {
    if (row == 0) {
        valueKind = ADV_VALUE_STEERING_SPEED_ENABLED;
        adjustValue(1);
    } else if (row == 1) {
        openValue(
            ADV_VALUE_STEERING_TURN_SPEED,
            0,
            SCREEN_ADV_STEERING_SPEED
        );
    } else if (row == 2) {
        openValue(
            ADV_VALUE_STEERING_RETURN_SPEED,
            0,
            SCREEN_ADV_STEERING_SPEED
        );
    }
}

void activateBrakeAbs(int row) {
    if (row == 0) {
        valueKind = ADV_VALUE_ABS_ENABLED;
        adjustValue(1);
    } else if (row == 1) {
        openValue(ADV_VALUE_ABS_CONTROL, 0, SCREEN_ADV_BRAKE_ABS);
    } else if (row == 2) {
        openValue(ADV_VALUE_ABS_TRIGGER, 0, SCREEN_ADV_BRAKE_ABS);
    } else if (row == 3) {
        openValue(ADV_VALUE_ABS_RELEASE, 0, SCREEN_ADV_BRAKE_ABS);
    } else if (row == 4) {
        openValue(ADV_VALUE_ABS_RATE, 0, SCREEN_ADV_BRAKE_ABS);
    } else if (row == 5) {
        openValue(ADV_VALUE_ABS_DELAY, 0, SCREEN_ADV_BRAKE_ABS);
    } else if (row == 6) {
        openValue(ADV_VALUE_ABS_DUTY, 0, SCREEN_ADV_BRAKE_ABS);
    } else if (row == 7) {
        openValue(ADV_VALUE_ABS_STEERING_MIX, 0, SCREEN_ADV_BRAKE_ABS);
    }
}

void activateMixEdit(int row) {
    if (row == 0) {
        valueKind = ADV_VALUE_MIX_ENABLED;
        valueItemIndex = mixIndex;
        adjustValue(1);
    } else if (row == 1) {
        valueKind = ADV_VALUE_MIX_SOURCE;
        valueItemIndex = mixIndex;
        adjustValue(1);
    }
    else if (row == 2) openValue(ADV_VALUE_MIX_CHANNEL, mixIndex, SCREEN_ADV_MIXES);
    else if (row == 3) openValue(ADV_VALUE_MIX_NEGATIVE_WEIGHT, mixIndex, SCREEN_ADV_MIXES);
    else if (row == 4) openValue(ADV_VALUE_MIX_POSITIVE_WEIGHT, mixIndex, SCREEN_ADV_MIXES);
    else if (row == 5) openValue(ADV_VALUE_MIX_OFFSET, mixIndex, SCREEN_ADV_MIXES);
    else if (row == 6) {
        ModelMixProfessionalConfig &config = workingModel.mixProfessional[mixIndex];
        config.mode = config.mode == MODEL_MIX_ADD
            ? MODEL_MIX_REPLACE : MODEL_MIX_ADD;
        workingDirty = true;
        redraw();
    }
    else if (row == 7) openValue(ADV_VALUE_MIX_SPEED, mixIndex, SCREEN_ADV_MIXES);
    else if (row == 8) openValue(ADV_VALUE_MIX_CONDITION, mixIndex, SCREEN_ADV_MIXES);
    else if (row == 9) {
        workingModel.mixProfessional[mixIndex].conditionInverted =
            !workingModel.mixProfessional[mixIndex].conditionInverted;
        workingDirty = true;
        redraw();
    }
}

void adjustValue(int direction) {
    switch (valueKind) {
        case ADV_VALUE_FAILSAFE_MODE: {
            int mode = (int)workingModel.failsafe.mode + direction;
            if (mode < FAILSAFE_HOLD) mode = FAILSAFE_CUSTOM;
            if (mode > FAILSAFE_CUSTOM) mode = FAILSAFE_HOLD;
            workingModel.failsafe.mode = (FailsafeMode)mode;
            break;
        }
        case ADV_VALUE_FAILSAFE_CHANNEL: {
            int value = workingModel.failsafe.channelPercent[valueItemIndex];
            workingModel.failsafe.channelPercent[valueItemIndex] =
                (int8_t)constrain(value + direction * 5, -100, 100);
            break;
        }
        case ADV_VALUE_CURVE_ENABLED:
            activeCurve().enabled = !activeCurve().enabled;
            break;
        case ADV_VALUE_CURVE_POINT: {
            ThrottleCurveSideConfig &curve = activeCurve();
            int value = curve.points[valueItemIndex];
            curve.points[valueItemIndex] =
                ThrottleCurveUtils_clampPowerPoint(
                    value + direction * 5
                );
            curve.enabled = true;
            break;
        }
        case ADV_VALUE_MIX_ENABLED:
            workingModel.mixes[valueItemIndex].enabled =
                !workingModel.mixes[valueItemIndex].enabled;
            break;
        case ADV_VALUE_MIX_SOURCE:
            {
                int source =
                    (int)workingModel.mixes[valueItemIndex].source + direction;
                if (source < 0) source = MODEL_MIX_SOURCE_COUNT - 1;
                if (source >= MODEL_MIX_SOURCE_COUNT) source = 0;
                workingModel.mixes[valueItemIndex].source =
                    (ModelMixSource)source;
            }
            break;
        case ADV_VALUE_MIX_CHANNEL: {
            int channel = workingModel.mixes[valueItemIndex].destinationChannel + direction;
            if (channel < 0) channel = CRSF_CHANNEL_COUNT - 1;
            if (channel >= CRSF_CHANNEL_COUNT) channel = 0;
            workingModel.mixes[valueItemIndex].destinationChannel = channel;
            break;
        }
        case ADV_VALUE_MIX_WEIGHT: {
            int weight = workingModel.mixes[valueItemIndex].weightPercent;
            workingModel.mixes[valueItemIndex].weightPercent =
                (int8_t)constrain(weight + direction * 5, -100, 100);
            break;
        }
        case ADV_VALUE_MIX_NEGATIVE_WEIGHT: {
            ModelMixAdvancedConfig &advanced =
                workingModel.mixAdvanced[valueItemIndex];
            advanced.negativeWeightPercent = (int8_t)constrain(
                (int)advanced.negativeWeightPercent + direction * 5,
                -100,
                100
            );
            break;
        }
        case ADV_VALUE_MIX_POSITIVE_WEIGHT: {
            ModelMixAdvancedConfig &advanced =
                workingModel.mixAdvanced[valueItemIndex];
            advanced.positiveWeightPercent = (int8_t)constrain(
                (int)advanced.positiveWeightPercent + direction * 5,
                -100,
                100
            );
            break;
        }
        case ADV_VALUE_MIX_CONDITION: {
            ModelMixAdvancedConfig &advanced =
                workingModel.mixAdvanced[valueItemIndex];
            int next = advanced.conditionInputSlot + direction;
            if (next < -1) next = RADIO_INPUT_SLOT_COUNT - 1;
            if (next >= RADIO_INPUT_SLOT_COUNT) next = -1;
            advanced.conditionInputSlot = (int8_t)next;
            break;
        }
        case ADV_VALUE_HOLD_ENABLED:
            workingModel.throttleHold.enabled =
                !workingModel.throttleHold.enabled;
            if (!workingModel.throttleHold.enabled) {
                RuntimeSafety_setThrottleHoldActive(false);
            }
            break;
        case ADV_VALUE_HOLD_CONTROL:
            workingModel.throttleHoldControlSlot = ControlAssignment_cycle(
                workingModel.throttleHoldControlSlot,
                CONTROL_ASSIGN_THROTTLE_HOLD,
                direction
            );
            break;
        case ADV_VALUE_HOLD_PERCENT: {
            int value = workingModel.throttleHold.holdPercent;
            workingModel.throttleHold.holdPercent =
                (int8_t)constrain(value + direction * 5, -100, 100);
            break;
        }
        case ADV_VALUE_STEERING_SPEED_ENABLED:
            workingModel.steeringSpeed.enabled =
                !workingModel.steeringSpeed.enabled;
            break;
        case ADV_VALUE_STEERING_TURN_SPEED: {
            int value = workingModel.steeringSpeed.turnPercent;
            workingModel.steeringSpeed.turnPercent =
                (uint8_t)constrain(value + direction * 5, 5, 100);
            break;
        }
        case ADV_VALUE_STEERING_RETURN_SPEED: {
            int value = workingModel.steeringSpeed.returnPercent;
            workingModel.steeringSpeed.returnPercent =
                (uint8_t)constrain(value + direction * 5, 5, 100);
            break;
        }
        case ADV_VALUE_ABS_ENABLED:
            workingModel.brakeAbs.enabled = !workingModel.brakeAbs.enabled;
            break;
        case ADV_VALUE_ABS_CONTROL:
            workingModel.brakeAbsControlSlot = ControlAssignment_cycle(
                workingModel.brakeAbsControlSlot,
                CONTROL_ASSIGN_BRAKE_ABS,
                direction
            );
            break;
        case ADV_VALUE_ABS_TRIGGER:
            workingModel.brakeAbs.triggerPercent = (uint8_t)constrain(
                (int)workingModel.brakeAbs.triggerPercent + direction * 5,
                5,
                100
            );
            break;
        case ADV_VALUE_ABS_RELEASE:
            workingModel.brakeAbs.releasePercent = (uint8_t)constrain(
                (int)workingModel.brakeAbs.releasePercent + direction * 5,
                0,
                100
            );
            break;
        case ADV_VALUE_ABS_RATE:
            workingModel.brakeAbs.pulseRateHz = (uint8_t)constrain(
                (int)workingModel.brakeAbs.pulseRateHz + direction,
                2,
                20
            );
            break;
        case ADV_VALUE_ABS_DELAY:
            workingModel.brakeAbsProfessional.delayMs = (uint16_t)constrain(
                (int)workingModel.brakeAbsProfessional.delayMs + direction * 25,
                0, 1000);
            break;
        case ADV_VALUE_ABS_DUTY:
            workingModel.brakeAbsProfessional.dutyPercent =
                (uint8_t)constrain(
                    (int)workingModel.brakeAbsProfessional.dutyPercent +
                        direction * 5,
                    5, 95);
            break;
        case ADV_VALUE_ABS_STEERING_MIX:
            workingModel.brakeAbsProfessional.steeringMixPercent =
                (uint8_t)constrain(
                    (int)workingModel.brakeAbsProfessional.steeringMixPercent +
                        direction * 5,
                    0, 100);
            break;
        case ADV_VALUE_MIX_OFFSET:
            workingModel.mixProfessional[valueItemIndex].offsetPercent =
                (int8_t)constrain(
                    (int)workingModel.mixProfessional[valueItemIndex].offsetPercent +
                        direction * 5,
                    -100, 100);
            break;
        case ADV_VALUE_MIX_SPEED:
            workingModel.mixProfessional[valueItemIndex].speedPercent =
                (uint8_t)constrain(
                    (int)workingModel.mixProfessional[valueItemIndex].speedPercent +
                        direction * 5,
                    1, 100);
            break;
        default:
            break;
    }
    workingDirty = true;
    redraw();
}

}  // namespace

void AdvancedSettingsEditor_begin(
    uint8_t modelIndex,
    AdvancedSettingsEditor_NavigateFn navigateCallback,
    AdvancedSettingsEditor_RedrawFn redrawCallback
) {
    activeModelIndex = modelIndex;
    navigateFn = navigateCallback;
    redrawFn = redrawCallback;
}

void AdvancedSettingsEditor_setActiveModelIndex(uint8_t index) {
    activeModelIndex = index;
    workingLoaded = false;
    workingDirty = false;
}

bool AdvancedSettingsEditor_ownsScreen(UiScreen screen) {
    return
        screen == SCREEN_ADV_FAILSAFE ||
        screen == SCREEN_ADV_THROTTLE_CURVE ||
        screen == SCREEN_ADV_THROTTLE_HOLD ||
        screen == SCREEN_ADV_STEERING_SPEED ||
        screen == SCREEN_ADV_BRAKE_ABS ||
        screen == SCREEN_ADV_MIXES ||
        screen == SCREEN_ADV_VALUE_EDIT;
}

bool AdvancedSettingsEditor_openFromAdvancedList(int itemIndex) {
    UiScreen destination;
    if (itemIndex == 0) destination = SCREEN_ADV_THROTTLE_CURVE;
    else if (itemIndex == 1) destination = SCREEN_ADV_THROTTLE_HOLD;
    else if (itemIndex == 2) destination = SCREEN_ADV_STEERING_SPEED;
    else if (itemIndex == 3) destination = SCREEN_ADV_BRAKE_ABS;
    else if (itemIndex == 4) destination = SCREEN_ADV_FAILSAFE;
    else if (itemIndex == 5) destination = SCREEN_ADV_MIXES;
    else return false;

    lastAdvancedIndex = itemIndex;
    loadWorkingModel();
    if (itemIndex == 0) editingReverseCurve = false;
    if (itemIndex == 5) mixIndex = 0;
    selected = 0;
    navigate(destination);
    return true;
}

int AdvancedSettingsEditor_lastAdvancedIndex() {
    return lastAdvancedIndex;
}

void AdvancedSettingsEditor_render(UiScreen screen) {
    if (!workingLoaded) loadWorkingModel();
    if (screen == SCREEN_ADV_FAILSAFE) {
        clampSelected(failsafeCount());
        AdvancedSettingsView_showFailsafe(workingModel, selected);
    } else if (screen == SCREEN_ADV_THROTTLE_CURVE) {
        clampSelected(7);
        UiManager_showThrottleCurve(
            workingModel.throttleCurve,
            editingReverseCurve,
            selected
        );
    } else if (screen == SCREEN_ADV_THROTTLE_HOLD) {
        clampSelected(4);
        AdvancedSettingsView_showThrottleHold(
            workingModel,
            RuntimeSafety_snapshot().throttleHoldActive,
            selected
        );
    } else if (screen == SCREEN_ADV_STEERING_SPEED) {
        clampSelected(3);
        AdvancedSettingsView_showSteeringSpeed(workingModel, selected);
    } else if (screen == SCREEN_ADV_BRAKE_ABS) {
        clampSelected(8);
        AdvancedSettingsView_showBrakeAbs(workingModel, selected);
    } else if (screen == SCREEN_ADV_MIXES) {
        clampSelected(10);
        AdvancedSettingsView_showMixTabbed(workingModel, mixIndex, selected);
    } else if (screen == SCREEN_ADV_VALUE_EDIT) {
        AdvancedSettingsView_showValue(
            workingModel,
            valueKind,
            valueItemIndex,
            editingReverseCurve
        );
    }
}

void AdvancedSettingsEditor_handleBack(UiScreen screen) {
    if (screen == SCREEN_ADV_VALUE_EDIT) {
        navigate(valueReturnScreen);
    } else {
        commitAndReturn();
    }
}

void AdvancedSettingsEditor_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
) {
    if (left) {
        AdvancedSettingsEditor_handleBack(screen);
        return;
    }
    if (screen == SCREEN_ADV_VALUE_EDIT) {
        if (up || right) adjustValue(1);
        else if (down) adjustValue(-1);
        else if (mid) navigate(valueReturnScreen);
        return;
    }

    int count = 0;
    if (screen == SCREEN_ADV_FAILSAFE) count = failsafeCount();
    else if (screen == SCREEN_ADV_THROTTLE_CURVE) count = 7;
    else if (screen == SCREEN_ADV_THROTTLE_HOLD) count = 4;
    else if (screen == SCREEN_ADV_STEERING_SPEED) count = 3;
    else if (screen == SCREEN_ADV_BRAKE_ABS) count = 8;
    else if (screen == SCREEN_ADV_MIXES) count = 10;
    if (screen == SCREEN_ADV_MIXES && right) {
        mixIndex = (mixIndex + 1) % MODEL_MIX_COUNT;
        redraw();
        return;
    }
    if (up) selected--;
    else if (down) selected++;
    if (up || down) {
        clampSelected(count);
        redraw();
        return;
    }
    if (!(mid || right)) return;
    if (screen == SCREEN_ADV_THROTTLE_CURVE) {
        if (selected <= 1) {
            activateCurve(selected);
        } else if (mid) {
            openValue(
                ADV_VALUE_CURVE_POINT,
                (uint8_t)(selected - 2),
                SCREEN_ADV_THROTTLE_CURVE
            );
        } else {
            adjustCurvePoint(1);
        }
        return;
    }
    if (screen == SCREEN_ADV_FAILSAFE) activateFailsafe(selected);
    else if (screen == SCREEN_ADV_THROTTLE_HOLD) activateThrottleHold(selected);
    else if (screen == SCREEN_ADV_STEERING_SPEED) activateSteeringSpeed(selected);
    else if (screen == SCREEN_ADV_BRAKE_ABS) activateBrakeAbs(selected);
    else if (screen == SCREEN_ADV_MIXES) activateMixEdit(selected);
}

void AdvancedSettingsEditor_handleTouch(UiScreen screen, int itemOrAction) {
    if (screen == SCREEN_ADV_THROTTLE_HOLD &&
        itemOrAction >= UI_ADV_DROPDOWN_HOLD_CONTROL_BASE &&
        itemOrAction < UI_ADV_DROPDOWN_HOLD_CONTROL_BASE + 64) {
        workingModel.throttleHoldControlSlot =
            ControlAssignment_slotForOption(
                workingModel,
                CONTROL_ASSIGN_THROTTLE_HOLD,
                itemOrAction - UI_ADV_DROPDOWN_HOLD_CONTROL_BASE);
        workingDirty = true;
        selected = 1;
        redraw();
        return;
    }
    if (screen == SCREEN_ADV_BRAKE_ABS &&
        itemOrAction >= UI_ADV_DROPDOWN_ABS_CONTROL_BASE &&
        itemOrAction < UI_ADV_DROPDOWN_ABS_CONTROL_BASE + 64) {
        workingModel.brakeAbsControlSlot = ControlAssignment_slotForOption(
            workingModel,
            CONTROL_ASSIGN_BRAKE_ABS,
            itemOrAction - UI_ADV_DROPDOWN_ABS_CONTROL_BASE);
        workingDirty = true;
        selected = 1;
        redraw();
        return;
    }
    if (screen == SCREEN_ADV_MIXES &&
        itemOrAction >= UI_ADV_DROPDOWN_MIX_SOURCE_BASE &&
        itemOrAction < UI_ADV_DROPDOWN_MIX_SOURCE_BASE + MODEL_MIX_SOURCE_COUNT) {
        workingModel.mixes[mixIndex].source = (ModelMixSource)(
            itemOrAction - UI_ADV_DROPDOWN_MIX_SOURCE_BASE);
        workingDirty = true;
        selected = 1;
        redraw();
        return;
    }
    if (screen == SCREEN_ADV_MIXES &&
        itemOrAction >= UI_ADV_DROPDOWN_MIX_TARGET_BASE &&
        itemOrAction < UI_ADV_DROPDOWN_MIX_TARGET_BASE + CRSF_CHANNEL_COUNT) {
        workingModel.mixes[mixIndex].destinationChannel = (uint8_t)(
            itemOrAction - UI_ADV_DROPDOWN_MIX_TARGET_BASE);
        workingDirty = true;
        selected = 2;
        redraw();
        return;
    }
    if (screen == SCREEN_ADV_MIXES &&
        itemOrAction >= UI_ADV_DROPDOWN_MIX_CONDITION_BASE &&
        itemOrAction < UI_ADV_DROPDOWN_MIX_CONDITION_BASE + 64) {
        workingModel.mixAdvanced[mixIndex].conditionInputSlot =
            ControlAssignment_slotForOption(
                workingModel,
                CONTROL_ASSIGN_MIX_CONDITION,
                itemOrAction - UI_ADV_DROPDOWN_MIX_CONDITION_BASE);
        workingDirty = true;
        selected = 8;
        redraw();
        return;
    }
    if (screen == SCREEN_ADV_MIXES &&
        itemOrAction >= UI_ADV_DROPDOWN_MIX_MODE_BASE &&
        itemOrAction < UI_ADV_DROPDOWN_MIX_MODE_BASE + 2) {
        workingModel.mixProfessional[mixIndex].mode = (ModelMixMode)(
            itemOrAction - UI_ADV_DROPDOWN_MIX_MODE_BASE);
        workingDirty = true;
        selected = 6;
        redraw();
        return;
    }
    if (screen == SCREEN_ADV_MIXES &&
        itemOrAction >= UI_ADV_DROPDOWN_MIX_CONDITION_POLARITY_BASE &&
        itemOrAction < UI_ADV_DROPDOWN_MIX_CONDITION_POLARITY_BASE + 2) {
        workingModel.mixProfessional[mixIndex].conditionInverted =
            itemOrAction != UI_ADV_DROPDOWN_MIX_CONDITION_POLARITY_BASE;
        workingDirty = true;
        selected = 9;
        redraw();
        return;
    }
    if (screen == SCREEN_ADV_THROTTLE_HOLD && itemOrAction == 1) {
        selected = 1;
        AdvancedSettingsView_openInlineDropdown(1, false);
        return;
    }
    if (screen == SCREEN_ADV_BRAKE_ABS && itemOrAction == 1) {
        selected = 1;
        AdvancedSettingsView_openInlineDropdown(1, false);
        return;
    }
    if (screen == SCREEN_ADV_MIXES &&
        (itemOrAction == 1 || itemOrAction == 2 || itemOrAction == 6 ||
         itemOrAction == 8 || itemOrAction == 9)) {
        selected = itemOrAction;
        AdvancedSettingsView_openInlineDropdown(itemOrAction, true);
        return;
    }
    if (itemOrAction == UI_GLOBAL_ACTION_SAVE) {
        if (
            screen == SCREEN_ADV_FAILSAFE ||
            screen == SCREEN_ADV_THROTTLE_CURVE ||
            screen == SCREEN_ADV_THROTTLE_HOLD ||
            screen == SCREEN_ADV_STEERING_SPEED ||
            screen == SCREEN_ADV_BRAKE_ABS ||
            screen == SCREEN_ADV_MIXES
        ) {
            commitAndReturn();
        }
        return;
    }
    if (screen == SCREEN_ADV_VALUE_EDIT) {
        if (itemOrAction == UI_VALUE_ACTION_DECREMENT) adjustValue(-1);
        else if (itemOrAction == UI_VALUE_ACTION_INCREMENT) adjustValue(1);
        else if (itemOrAction == UI_VALUE_ACTION_SAVE) navigate(valueReturnScreen);
        return;
    }
    if (screen == SCREEN_ADV_MIXES &&
        itemOrAction >= UI_TABBED_MENU_ACTION_TAB_BASE &&
        itemOrAction < UI_TABBED_MENU_ACTION_TAB_BASE + MODEL_MIX_COUNT) {
        mixIndex = (uint8_t)(
            itemOrAction - UI_TABBED_MENU_ACTION_TAB_BASE);
        selected = 0;
        redraw();
        return;
    }
    if (screen == SCREEN_ADV_THROTTLE_CURVE) {
        if (UiCurveEditorView_isPointValueAction(itemOrAction)) {
            const uint8_t point = UiCurveEditorView_actionPoint(itemOrAction);
            if (point < 5) {
                ThrottleCurveSideConfig &curve = activeCurve();
                curve.points[point] =
                    ThrottleCurveUtils_clampPowerPoint(
                        (int)UiCurveEditorView_actionValue(itemOrAction)
                    );
                curve.enabled = true;
                workingDirty = true;
                selected = point + 2;
            }
            return;
        }
        if (itemOrAction == UI_CURVE_ACTION_DECREMENT) {
            adjustCurvePoint(-1);
            return;
        }
        if (itemOrAction == UI_CURVE_ACTION_INCREMENT) {
            adjustCurvePoint(1);
            return;
        }
        if (itemOrAction == UI_CURVE_ACTION_LINEAR) {
            resetLinearCurve();
            return;
        }
    }
    if (itemOrAction < 0) return;
    selected = itemOrAction;
    if (screen == SCREEN_ADV_FAILSAFE) activateFailsafe(selected);
    else if (screen == SCREEN_ADV_THROTTLE_CURVE) activateCurve(selected);
    else if (screen == SCREEN_ADV_THROTTLE_HOLD) activateThrottleHold(selected);
    else if (screen == SCREEN_ADV_STEERING_SPEED) activateSteeringSpeed(selected);
    else if (screen == SCREEN_ADV_BRAKE_ABS) activateBrakeAbs(selected);
    else if (screen == SCREEN_ADV_MIXES) activateMixEdit(selected);
}

void AdvancedSettingsEditor_handleFocus(UiScreen screen, int itemIndex) {
    int count = 0;
    if (screen == SCREEN_ADV_FAILSAFE) count = failsafeCount();
    else if (screen == SCREEN_ADV_THROTTLE_CURVE) count = 7;
    else if (screen == SCREEN_ADV_THROTTLE_HOLD) count = 4;
    else if (screen == SCREEN_ADV_STEERING_SPEED) count = 3;
    else if (screen == SCREEN_ADV_BRAKE_ABS) count = 8;
    else if (screen == SCREEN_ADV_MIXES) count = 10;
    if (itemIndex >= 0 && itemIndex < count) selected = itemIndex;
}
