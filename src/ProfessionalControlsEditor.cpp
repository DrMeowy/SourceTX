#include "ProfessionalControlsEditor.h"

#include "ControlAssignment.h"
#include "ModelManager.h"
#include "ModelSignalProcessor.h"
#include "ProfessionalControlsView.h"
#include "SharedState.h"
#include "UiGlobalActions.h"
#include "UiManager.h"
#include "UiValueEditorView.h"

namespace {

ProfessionalControlsEditor_NavigateFn navigateFn = nullptr;
ProfessionalControlsEditor_RedrawFn redrawFn = nullptr;
uint8_t activeModelIndex = 1;
ModelConfig workingModel;
bool loaded = false;
bool dirty = false;
bool safetyDirty = false;
int selected = 0;
int lastAdvancedIndex = 8;
uint8_t assignmentIndex = 0;
UiScreen valueReturnScreen = SCREEN_ADV_THROTTLE_SPEED;
int valueRow = 1;

void navigate(UiScreen screen) { if (navigateFn != nullptr) navigateFn(screen); }
void redraw() { if (redrawFn != nullptr) redrawFn(); }

void load() {
    uint8_t index = activeModelIndex;
    if (!SharedState_getActiveModel(workingModel, index)) {
        workingModel = ModelManager_createDefaultModel(activeModelIndex);
    }
    loaded = true;
    dirty = false;
}

void publish() {
    dirty = true;
    if (!ModelManager_previewActiveModel(activeModelIndex, workingModel)) {
        UiManager_showRuntimeToast("PREVIEW FAILED", "LIVE MODEL SYNC ERROR");
    }
}

void markSafetyCritical() {
    dirty = true;
    safetyDirty = true;
}

bool commit() {
    if (!dirty) return true;
    const ActiveModelCommitPolicy policy = safetyDirty
        ? ACTIVE_MODEL_COMMIT_REQUIRE_PREFLIGHT
        : ACTIVE_MODEL_COMMIT_LIVE_TUNING;
    if (!ModelManager_commitActiveModel(
            activeModelIndex,
            workingModel,
            policy
        )) {
        UiManager_showRuntimeToast(
            "SAVE FAILED",
            "PRO CONTROL SETTINGS REMAIN UNSAVED"
        );
        return false;
    }
    dirty = false;
    safetyDirty = false;
    return true;
}

void wrap(int count) {
    if (selected < 0) selected = count - 1;
    if (selected >= count) selected = 0;
}

void openValue(UiScreen returnScreen, int row) {
    valueReturnScreen = returnScreen;
    valueRow = row;
    navigate(SCREEN_ADV_PRO_CONTROL_VALUE);
}

void adjustValue(int direction) {
    if (valueReturnScreen == SCREEN_ADV_THROTTLE_SPEED) {
        uint8_t &value = valueRow == 1
            ? workingModel.throttleSpeed.accelerationPercent
            : workingModel.throttleSpeed.returnPercent;
        value = (uint8_t)constrain((int)value + direction * 5, 1, 100);
    } else {
        GyroGainConfig &gyro = workingModel.gyroGain;
        int8_t *value = valueRow == 3
            ? &gyro.fixedGainPercent
            : (valueRow == 4
                ? &gyro.minimumGainPercent
                : &gyro.maximumGainPercent);
        *value = (int8_t)constrain((int)*value + direction * 5, -100, 100);
        if (gyro.minimumGainPercent > gyro.maximumGainPercent) {
            if (valueRow == 4) {
                gyro.maximumGainPercent = gyro.minimumGainPercent;
            } else {
                gyro.minimumGainPercent = gyro.maximumGainPercent;
            }
        }
    }
    publish();
    redraw();
}

void activate(UiScreen screen, int row) {
    if (screen == SCREEN_ADV_CONTROL_ASSIGNMENTS) {
        assignmentIndex = (uint8_t)row;
        selected = 0;
        navigate(SCREEN_ADV_CONTROL_ASSIGNMENT_EDIT);
        return;
    }
    if (screen == SCREEN_ADV_CONTROL_ASSIGNMENT_EDIT) {
        ProfessionalControlsView_openDropdown(row);
        return;
    }
    if (screen == SCREEN_ADV_THROTTLE_SPEED) {
        if (row == 0) ProfessionalControlsView_openDropdown(row);
        else openValue(screen, row);
        return;
    }
    if (screen == SCREEN_ADV_GYRO_GAIN) {
        if (row == 0 || row == 1 || row == 2 || row == 6) {
            ProfessionalControlsView_openDropdown(row);
        } else openValue(screen, row);
    }
}

}  // namespace

void ProfessionalControlsEditor_begin(
    uint8_t modelIndex,
    ProfessionalControlsEditor_NavigateFn navigateCallback,
    ProfessionalControlsEditor_RedrawFn redrawCallback
) {
    activeModelIndex = modelIndex;
    navigateFn = navigateCallback;
    redrawFn = redrawCallback;
}

void ProfessionalControlsEditor_setActiveModelIndex(uint8_t modelIndex) {
    activeModelIndex = modelIndex;
    loaded = false;
    dirty = false;
    safetyDirty = false;
}

bool ProfessionalControlsEditor_openFromAdvancedList(int itemIndex) {
    if (itemIndex < 8 || itemIndex > 10) return false;
    lastAdvancedIndex = itemIndex;
    load();
    selected = 0;
    const UiScreen screen = itemIndex == 8
        ? SCREEN_ADV_CONTROL_ASSIGNMENTS
        : (itemIndex == 9 ? SCREEN_ADV_THROTTLE_SPEED : SCREEN_ADV_GYRO_GAIN);
    navigate(screen);
    return true;
}

int ProfessionalControlsEditor_lastAdvancedIndex() { return lastAdvancedIndex; }

bool ProfessionalControlsEditor_ownsScreen(UiScreen screen) {
    return screen == SCREEN_ADV_CONTROL_ASSIGNMENTS ||
        screen == SCREEN_ADV_CONTROL_ASSIGNMENT_EDIT ||
        screen == SCREEN_ADV_THROTTLE_SPEED ||
        screen == SCREEN_ADV_GYRO_GAIN ||
        screen == SCREEN_ADV_PRO_CONTROL_VALUE;
}

void ProfessionalControlsEditor_render(UiScreen screen) {
    if (!loaded) load();
    if (screen == SCREEN_ADV_CONTROL_ASSIGNMENTS) {
        wrap(MODEL_CONTROL_ASSIGNMENT_COUNT);
        ProfessionalControlsView_showAssignments(workingModel, selected);
    } else if (screen == SCREEN_ADV_CONTROL_ASSIGNMENT_EDIT) {
        wrap(5);
        ProfessionalControlsView_showAssignmentEdit(
            workingModel, assignmentIndex, selected);
    } else if (screen == SCREEN_ADV_THROTTLE_SPEED) {
        wrap(3);
        ProfessionalControlsView_showThrottleSpeed(workingModel, selected);
    } else if (screen == SCREEN_ADV_GYRO_GAIN) {
        wrap(7);
        ProfessionalControlsView_showGyro(workingModel, selected);
    } else if (screen == SCREEN_ADV_PRO_CONTROL_VALUE) {
        ProfessionalControlsView_showValue(
            workingModel, valueReturnScreen, valueRow);
    }
}

void ProfessionalControlsEditor_handleBack(UiScreen screen) {
    if (screen == SCREEN_ADV_PRO_CONTROL_VALUE) {
        selected = valueRow;
        navigate(valueReturnScreen);
        return;
    }
    if (screen == SCREEN_ADV_CONTROL_ASSIGNMENT_EDIT) {
        selected = assignmentIndex;
        navigate(SCREEN_ADV_CONTROL_ASSIGNMENTS);
        return;
    }
    if (!commit()) return;
    loaded = false;
    navigate(SCREEN_SETTINGS_ADVANCED);
}

void ProfessionalControlsEditor_handleInput(
    UiScreen screen, bool left, bool right, bool up, bool down, bool mid
) {
    if (left) { ProfessionalControlsEditor_handleBack(screen); return; }
    if (screen == SCREEN_ADV_PRO_CONTROL_VALUE) {
        if (up || right) adjustValue(1);
        else if (down) adjustValue(-1);
        else if (mid) navigate(valueReturnScreen);
        return;
    }
    const int count = screen == SCREEN_ADV_CONTROL_ASSIGNMENTS
        ? MODEL_CONTROL_ASSIGNMENT_COUNT
        : (screen == SCREEN_ADV_CONTROL_ASSIGNMENT_EDIT ? 5
            : (screen == SCREEN_ADV_THROTTLE_SPEED ? 3 : 7));
    if (up) selected--;
    else if (down) selected++;
    else if (mid || right) { activate(screen, selected); return; }
    else return;
    wrap(count);
    redraw();
}

void ProfessionalControlsEditor_handleTouch(UiScreen screen, int action) {
    if (screen == SCREEN_ADV_PRO_CONTROL_VALUE) {
        if (action == UI_VALUE_ACTION_DECREMENT) adjustValue(-1);
        else if (action == UI_VALUE_ACTION_INCREMENT) adjustValue(1);
        else if (action == UI_VALUE_ACTION_SAVE) navigate(valueReturnScreen);
        return;
    }
    if (screen == SCREEN_ADV_CONTROL_ASSIGNMENT_EDIT) {
        ModelControlAssignment &assignment =
            workingModel.controlAssignments[assignmentIndex];
        if (action >= UI_PRO_ACTION_BASE &&
            action < UI_PRO_ACTION_BASE + MODEL_CONTROL_ACTION_COUNT) {
            assignment.action = (ModelControlAction)(action - UI_PRO_ACTION_BASE);
            const ControlAssignmentPurpose purpose =
                ControlAssignment_purposeForAction(assignment.action);
            if (!ControlAssignment_slotEligible(
                    assignment.inputSlot, purpose)) {
                assignment.inputSlot = -1;
            }
        } else if (action >= UI_PRO_CONTROL_BASE &&
            action < UI_PRO_CONTROL_BASE + 64) {
            assignment.inputSlot = ControlAssignment_slotForOption(
                workingModel,
                ControlAssignment_purposeForAction(assignment.action),
                action - UI_PRO_CONTROL_BASE);
        } else if (action >= UI_PRO_CHANNEL_BASE &&
            action < UI_PRO_CHANNEL_BASE + CRSF_CHANNEL_COUNT) {
            assignment.targetChannel = (uint8_t)(action - UI_PRO_CHANNEL_BASE);
        } else if (action >= UI_PRO_STEP_BASE &&
            action < UI_PRO_STEP_BASE + 5) {
            static const uint8_t steps[] = {1, 2, 5, 10, 20};
            assignment.stepPercent = steps[action - UI_PRO_STEP_BASE];
        } else if (action >= UI_PRO_REVERSE_BASE &&
            action < UI_PRO_REVERSE_BASE + 2) {
            assignment.reversed = action != UI_PRO_REVERSE_BASE;
        } else if (action >= 0 && action < 5) {
            selected = action;
            activate(screen, selected);
            return;
        } else return;
        markSafetyCritical();
        redraw();
        return;
    }
    if (screen == SCREEN_ADV_THROTTLE_SPEED &&
        action >= UI_PRO_ENABLED_BASE && action < UI_PRO_ENABLED_BASE + 2) {
        workingModel.throttleSpeed.enabled =
            action != UI_PRO_ENABLED_BASE;
        publish(); redraw(); return;
    }
    if (screen == SCREEN_ADV_GYRO_GAIN) {
        GyroGainConfig &gyro = workingModel.gyroGain;
        if (action >= UI_PRO_ENABLED_BASE &&
            action < UI_PRO_ENABLED_BASE + 2) {
            gyro.enabled = action != UI_PRO_ENABLED_BASE;
        } else if (action >= UI_PRO_CHANNEL_BASE &&
            action < UI_PRO_CHANNEL_BASE + CRSF_CHANNEL_COUNT) {
            gyro.outputChannel = (uint8_t)(action - UI_PRO_CHANNEL_BASE);
        } else if (action >= UI_PRO_CONTROL_BASE &&
            action < UI_PRO_CONTROL_BASE + 64) {
            gyro.controlSlot = ControlAssignment_slotForOption(
                workingModel, CONTROL_ASSIGN_ANALOG_DIAL,
                action - UI_PRO_CONTROL_BASE);
        } else if (action >= UI_PRO_REVERSE_BASE &&
            action < UI_PRO_REVERSE_BASE + 2) {
            gyro.reversed = action != UI_PRO_REVERSE_BASE;
        } else if (action >= 0 && action < 7) {
            selected = action; activate(screen, selected); return;
        } else return;
        markSafetyCritical(); redraw(); return;
    }
    const int count = screen == SCREEN_ADV_CONTROL_ASSIGNMENTS
        ? MODEL_CONTROL_ASSIGNMENT_COUNT
        : (screen == SCREEN_ADV_THROTTLE_SPEED ? 3 : 7);
    if (action < 0 || action >= count) return;
    selected = action;
    activate(screen, selected);
}

void ProfessionalControlsEditor_handleFocus(UiScreen screen, int itemIndex) {
    const int count = screen == SCREEN_ADV_CONTROL_ASSIGNMENTS
        ? MODEL_CONTROL_ASSIGNMENT_COUNT
        : (screen == SCREEN_ADV_CONTROL_ASSIGNMENT_EDIT ? 5
            : (screen == SCREEN_ADV_THROTTLE_SPEED ? 3 : 7));
    if (itemIndex >= 0 && itemIndex < count) selected = itemIndex;
}
