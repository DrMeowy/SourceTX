#include "SurfaceSetupEditor.h"

#include <stdio.h>
#include <string.h>

#include "ModelManager.h"
#include "ModelSignalProcessor.h"
#include "SharedState.h"
#include "SurfaceSetupView.h"
#include "UiGlobalActions.h"
#include "UiManager.h"
#include "UiModelRenameView.h"
#include "UiValueEditorView.h"
#include "ControlAssignment.h"
#include "UiTabbedMenuView.h"

namespace {

SurfaceSetupEditor_NavigateFn navigateFn = nullptr;
SurfaceSetupEditor_RedrawFn redrawFn = nullptr;
uint8_t activeModelIndex = 1;
ModelConfig workingModel;
bool loaded = false;
bool dirty = false;
bool safetyDirty = false;
int selected = 0;
int lastAdvancedIndex = 6;
uint8_t editProfile = 0;
uint8_t editProfileRow = 1;
uint8_t editDualEscRow = 4;
uint8_t editPunchRow = 1;
uint8_t editIdleUpRow = 1;
uint8_t editDragBrakeRow = 1;
uint8_t editSpeedSteerRow = 1;
uint8_t editBrakeBiasRow = 3;
uint8_t editCruiseRow = 1;
uint8_t editThermalRow = 1;
uint8_t renameCursor = 0;
char renameOriginal[DRIVE_PROFILE_NAME_LENGTH] = {0};

void navigate(UiScreen screen) {
    if (navigateFn != nullptr) navigateFn(screen);
}

void redraw() {
    if (redrawFn != nullptr) redrawFn();
}

void loadModel() {
    uint8_t index = activeModelIndex;
    if (!SharedState_getActiveModel(workingModel, index)) {
        workingModel = ModelManager_createDefaultModel(activeModelIndex);
    }
    loaded = true;
    dirty = false;
    safetyDirty = false;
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
    if (!loaded || !dirty) return true;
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
            "SURFACE SETTINGS REMAIN UNSAVED"
        );
        return false;
    }
    dirty = false;
    safetyDirty = false;
    return true;
}

void wrapSelection(int count) {
    if (selected < 0) selected = count - 1;
    else if (selected >= count) selected = 0;
}

uint8_t cycleDistinctChannel(
    uint8_t current,
    uint8_t unavailable,
    int direction
) {
    int next = current;
    do {
        next += direction >= 0 ? 1 : -1;
        if (next < 0) next = CRSF_CHANNEL_COUNT - 1;
        if (next >= CRSF_CHANNEL_COUNT) next = 0;
    } while (next == unavailable);
    return (uint8_t)next;
}

void adjustProfileValue(uint8_t row, int direction) {
    DriveProfileConfig &profile = workingModel.driveProfiles.profiles[editProfile];
    if (row == 0) {
        workingModel.driveModeControlSlot = ControlAssignment_cycle(
            workingModel.driveModeControlSlot,
            CONTROL_ASSIGN_DRIVE_MODE,
            direction
        );
    } else if (row == 3 || row == 5 || row == 6) {
        uint8_t *rate = &profile.steeringRatePercent;
        if (row == 5) rate = &profile.throttleRatePercent;
        if (row == 6) {
            rate = &workingModel.driveProfileBrakeRatePercent[editProfile];
        }
        *rate = (uint8_t)constrain((int)*rate + direction * 5, 0, 100);
    } else if (row == 4 || row == 7) {
        int8_t *expo = row == 4
            ? &profile.steeringExpoPercent
            : &profile.throttleExpoPercent;
        *expo = (int8_t)constrain((int)*expo + direction * 5, -100, 100);
    } else return;
    if (row == 0) markSafetyCritical();
    else publish();
    ModelSignalProcessor_requestDynamicReset();
    redraw();
}

void adjustDualEscValue(uint8_t row, int direction) {
    DualEscConfig &config = workingModel.dualEsc;
    if (row == 4) {
        config.biasPercent = (int8_t)constrain(
            (int)config.biasPercent + direction * 5, -100, 100);
    } else if (row == 7) {
        config.diffThrustGainPercent = (uint8_t)constrain(
            (int)config.diffThrustGainPercent + direction * 5, 0, 100);
    } else return;
    markSafetyCritical();
    redraw();
}

void adjustDualEsc(int row, int direction) {
    DualEscConfig &config = workingModel.dualEsc;
    if (row == 0) config.enabled = !config.enabled;
    else if (row == 1) {
        int mode = (int)config.mode + direction;
        if (mode < DUAL_ESC_MOA_CRAWLER) mode = DUAL_ESC_SYNC_TWIN;
        if (mode > DUAL_ESC_SYNC_TWIN) mode = DUAL_ESC_MOA_CRAWLER;
        config.mode = (DualEscMode)mode;
    } else if (row == 2 || row == 3) {
        uint8_t &channel = row == 2 ? config.primaryChannel : config.secondaryChannel;
        const uint8_t other = row == 2
            ? config.secondaryChannel
            : config.primaryChannel;
        channel = cycleDistinctChannel(channel, other, direction);
    } else if (row == 4) {
        config.biasPercent = (int8_t)constrain(
            (int)config.biasPercent + direction * 5, -100, 100);
    } else if (row == 5) {
        workingModel.dualEsc.biasControlSlot = ControlAssignment_cycle(
            workingModel.dualEsc.biasControlSlot,
            CONTROL_ASSIGN_DUAL_ESC_BIAS,
            direction);
    } else if (row == 6) {
        workingModel.dualEsc.digControlSlot = ControlAssignment_cycle(
            workingModel.dualEsc.digControlSlot,
            CONTROL_ASSIGN_DUAL_ESC_DIG,
            direction);
    } else if (row == 7) {
        config.diffThrustGainPercent = (uint8_t)constrain(
            (int)config.diffThrustGainPercent + direction * 5, 0, 100);
    }
    markSafetyCritical();
    redraw();
}

void adjustPunchValue(uint8_t row, int direction) {
    ThrottlePunchConfig &config = workingModel.throttlePunch;
    if (row == 1) {
        config.punchPercent = (uint8_t)constrain(
            (int)config.punchPercent + direction * 5, 0, 100);
    } else if (row == 2) {
        int next = (int)config.durationMs + direction * 50;
        if (next < 0) next = 0;
        if (next > 2000) next = 2000;
        config.durationMs = (uint16_t)next;
    } else if (row == 3) {
        config.triggerThresholdPercent = (uint8_t)constrain(
            (int)config.triggerThresholdPercent + direction * 1, 1, 20);
    } else return;
    markSafetyCritical();
    redraw();
}

void adjustPunch(int row, int direction) {
    ThrottlePunchConfig &config = workingModel.throttlePunch;
    if (row == 0) config.enabled = !config.enabled;
    else if (row == 1) {
        config.punchPercent = (uint8_t)constrain(
            (int)config.punchPercent + direction * 5, 0, 100);
    } else if (row == 2) {
        int next = (int)config.durationMs + direction * 50;
        if (next < 0) next = 0;
        if (next > 2000) next = 2000;
        config.durationMs = (uint16_t)next;
    } else if (row == 3) {
        config.triggerThresholdPercent = (uint8_t)constrain(
            (int)config.triggerThresholdPercent + direction * 1, 1, 20);
    }
    markSafetyCritical();
    redraw();
}

void adjustIdleUpCutValue(uint8_t row, int direction) {
    if (row == 1) {
        workingModel.idleUp.offsetPercent = (int8_t)constrain(
            (int)workingModel.idleUp.offsetPercent + direction * 2, 0, 50);
    } else if (row == 4) {
        workingModel.engineCut.cutPositionPercent = (int8_t)constrain(
            (int)workingModel.engineCut.cutPositionPercent + direction * 5, -100, 0);
    } else return;
    markSafetyCritical();
    redraw();
}

void adjustIdleUpCut(int row, int direction) {
    if (row == 0) workingModel.idleUp.enabled = !workingModel.idleUp.enabled;
    else if (row == 1) {
        workingModel.idleUp.offsetPercent = (int8_t)constrain(
            (int)workingModel.idleUp.offsetPercent + direction * 2, 0, 50);
    } else if (row == 2) {
        workingModel.idleUp.controlSlot = ControlAssignment_cycle(
            workingModel.idleUp.controlSlot,
            CONTROL_ASSIGN_IDLE_UP,
            direction);
    } else if (row == 3) workingModel.engineCut.enabled = !workingModel.engineCut.enabled;
    else if (row == 4) {
        workingModel.engineCut.cutPositionPercent = (int8_t)constrain(
            (int)workingModel.engineCut.cutPositionPercent + direction * 5, -100, 0);
    } else if (row == 5) {
        workingModel.engineCut.controlSlot = ControlAssignment_cycle(
            workingModel.engineCut.controlSlot,
            CONTROL_ASSIGN_ENGINE_CUT,
            direction);
    }
    markSafetyCritical();
    redraw();
}

void adjustDragBrakeValue(uint8_t row, int direction) {
    if (row == 1) {
        workingModel.dragBrake.brakePercent = (uint8_t)constrain(
            (int)workingModel.dragBrake.brakePercent + direction * 5, 0, 100);
    } else return;
    markSafetyCritical();
    redraw();
}

void adjustDragBrake(int row, int direction) {
    if (row == 0) workingModel.dragBrake.enabled = !workingModel.dragBrake.enabled;
    else if (row == 1) {
        workingModel.dragBrake.brakePercent = (uint8_t)constrain(
            (int)workingModel.dragBrake.brakePercent + direction * 5, 0, 100);
    }
    markSafetyCritical();
    redraw();
}

void adjustSpeedSteerValue(uint8_t row, int direction) {
    if (row == 1) {
        workingModel.speedSteering.startSpeedKmH = (uint8_t)constrain(
            (int)workingModel.speedSteering.startSpeedKmH + direction * 5, 5, 150);
    } else if (row == 2) {
        workingModel.speedSteering.maxSpeedKmH = (uint8_t)constrain(
            (int)workingModel.speedSteering.maxSpeedKmH + direction * 5, 10, 250);
    } else if (row == 3) {
        workingModel.speedSteering.minRatePercent = (uint8_t)constrain(
            (int)workingModel.speedSteering.minRatePercent + direction * 5, 10, 100);
    } else return;
    publish();
    redraw();
}

void adjustSpeedSteer(int row, int direction) {
    if (row == 0) workingModel.speedSteering.enabled = !workingModel.speedSteering.enabled;
    else if (row == 1) {
        workingModel.speedSteering.startSpeedKmH = (uint8_t)constrain(
            (int)workingModel.speedSteering.startSpeedKmH + direction * 5, 5, 150);
    } else if (row == 2) {
        workingModel.speedSteering.maxSpeedKmH = (uint8_t)constrain(
            (int)workingModel.speedSteering.maxSpeedKmH + direction * 5, 10, 250);
    } else if (row == 3) {
        workingModel.speedSteering.minRatePercent = (uint8_t)constrain(
            (int)workingModel.speedSteering.minRatePercent + direction * 5, 10, 100);
    }
    publish();
    redraw();
}

void adjustBrakeBiasValue(uint8_t row, int direction) {
    if (row == 3) {
        workingModel.brakeBias.balancePercent = (int8_t)constrain(
            (int)workingModel.brakeBias.balancePercent + direction * 5, -100, 100);
    } else if (row == 4) {
        workingModel.brakeBias.cornerReleasePercent = (uint8_t)constrain(
            (int)workingModel.brakeBias.cornerReleasePercent + direction * 5, 0, 100);
    } else return;
    markSafetyCritical();
    redraw();
}

void adjustBrakeBias(int row, int direction) {
    BrakeBiasConfig &config = workingModel.brakeBias;
    if (row == 0) config.enabled = !config.enabled;
    else if (row == 1 || row == 2) {
        uint8_t &channel = row == 1 ? config.frontChannel : config.rearChannel;
        const uint8_t other = row == 1
            ? config.rearChannel
            : config.frontChannel;
        channel = cycleDistinctChannel(channel, other, direction);
    } else if (row == 3) {
        config.balancePercent = (int8_t)constrain(
            (int)config.balancePercent + direction * 5, -100, 100);
    } else if (row == 4) {
        config.cornerReleasePercent = (uint8_t)constrain(
            (int)config.cornerReleasePercent + direction * 5, 0, 100);
    }
    markSafetyCritical();
    redraw();
}

void adjustAuxControls(int row, int direction) {
    AuxControlConfig &config = workingModel.auxControl;
    if (row == 0) config.winchEnabled = !config.winchEnabled;
    else if (row == 1) {
        config.winchChannel = cycleDistinctChannel(
            config.winchChannel, config.lightsChannel, direction);
    } else if (row == 2) {
        config.winchSpeed1Percent = (uint8_t)constrain(
            (int)config.winchSpeed1Percent + direction * 5, 0, 100);
    } else if (row == 3) {
        config.winchSpeed2Percent = (uint8_t)constrain(
            (int)config.winchSpeed2Percent + direction * 5, 0, 100);
    } else if (row == 4) {
        config.winchControlSlot = ControlAssignment_cycle(
            config.winchControlSlot,
            CONTROL_ASSIGN_WINCH,
            direction);
    } else if (row == 5) config.lightsEnabled = !config.lightsEnabled;
    else if (row == 6) {
        config.lightsChannel = cycleDistinctChannel(
            config.lightsChannel, config.winchChannel, direction);
    } else if (row == 7) {
        config.lightsControlSlot = ControlAssignment_cycle(
            config.lightsControlSlot,
            CONTROL_ASSIGN_LIGHTS,
            direction);
    }
    markSafetyCritical();
    redraw();
}

void adjustCruise(int row, int direction) {
    CruiseControlConfig &config = workingModel.cruiseControl;
    if (row == 0) config.enabled = !config.enabled;
    else if (row == 1) {
        config.targetPercent = (uint8_t)constrain(
            (int)config.targetPercent + direction * 5, 1, 100);
    } else if (row == 2) {
        config.cancelOnBrake = !config.cancelOnBrake;
    } else if (row == 3) {
        config.controlSlot = ControlAssignment_cycle(
            config.controlSlot,
            CONTROL_ASSIGN_CRUISE_CONTROL,
            direction);
    }
    markSafetyCritical();
    redraw();
}

void adjustCruiseValue(uint8_t row, int direction) {
    CruiseControlConfig &config = workingModel.cruiseControl;
    if (row == 1) {
        config.targetPercent = (uint8_t)constrain(
            (int)config.targetPercent + direction, 1, 100);
    }
    markSafetyCritical();
    redraw();
}

void adjustThermal(int row, int direction) {
    ThermalProtectionConfig &config = workingModel.thermalProtection;
    if (row == 0) config.enabled = !config.enabled;
    else if (row == 1) {
        config.warningTempC = (uint8_t)constrain(
            (int)config.warningTempC + direction * 5, 0, 120);
    } else if (row == 2) {
        config.limitTempC = (uint8_t)constrain(
            (int)config.limitTempC + direction * 5, 0, 130);
    } else if (row == 3) {
        config.limpThrottlePercent = (uint8_t)constrain(
            (int)config.limpThrottlePercent + direction * 5, 10, 60);
    } else if (row == 4) {
        config.maxCurrentAmps = (uint16_t)constrain(
            (int)config.maxCurrentAmps + direction * 10, 0, 300);
    }
    markSafetyCritical();
    redraw();
}

void adjustThermalValue(uint8_t row, int direction) {
    ThermalProtectionConfig &config = workingModel.thermalProtection;
    if (row == 1) {
        config.warningTempC = (uint8_t)constrain(
            (int)config.warningTempC + direction, 0, 120);
    } else if (row == 2) {
        config.limitTempC = (uint8_t)constrain(
            (int)config.limitTempC + direction, 0, 130);
    } else if (row == 3) {
        config.limpThrottlePercent = (uint8_t)constrain(
            (int)config.limpThrottlePercent + direction, 10, 60);
    } else if (row == 4) {
        config.maxCurrentAmps = (uint16_t)constrain(
            (int)config.maxCurrentAmps + direction * 5, 0, 300);
    }
    markSafetyCritical();
    redraw();
}

void beginRename() {
    snprintf(renameOriginal, sizeof(renameOriginal), "%s",
        workingModel.driveProfileNames[editProfile]);
    renameCursor = strnlen(
        workingModel.driveProfileNames[editProfile],
        DRIVE_PROFILE_NAME_LENGTH
    );
    editProfileRow = 2;
    navigate(SCREEN_ADV_DRIVE_PROFILE_RENAME);
}

void finishRename(bool save) {
    char *name = workingModel.driveProfileNames[editProfile];
    if (!save) {
        snprintf(name, DRIVE_PROFILE_NAME_LENGTH, "%s", renameOriginal);
    } else {
        size_t length = strnlen(name, DRIVE_PROFILE_NAME_LENGTH);
        while (length > 0 && name[length - 1] == ' ') name[--length] = '\0';
        size_t first = 0;
        while (name[first] == ' ') first++;
        if (first > 0 && name[first] != '\0') {
            memmove(name, &name[first], strlen(&name[first]) + 1);
        }
        if (name[0] == '\0') snprintf(
            name,
            DRIVE_PROFILE_NAME_LENGTH,
            "MODE %u",
            editProfile + 1
        );
        publish();
    }
    selected = 2;
    navigate(SCREEN_ADV_DRIVE_PROFILES);
}

void handleRenameAction(int action) {
    char *name = workingModel.driveProfileNames[editProfile];
    size_t length = strnlen(name, DRIVE_PROFILE_NAME_LENGTH);
    if (renameCursor > length) renameCursor = (uint8_t)length;
    if (action == UI_GLOBAL_ACTION_SAVE) {
        finishRename(true);
        return;
    }
    if ((action >= 'A' && action <= 'Z') ||
        (action >= '0' && action <= '9') || action == ' ' ||
        action == '-' || action == '_') {
        if (length < DRIVE_PROFILE_NAME_LENGTH - 1) {
            memmove(&name[renameCursor + 1], &name[renameCursor],
                length - renameCursor + 1);
            name[renameCursor++] = (char)action;
        }
    } else if (action == UI_MODEL_RENAME_BACKSPACE) {
        if (renameCursor > 0 && length > 0) {
            memmove(&name[renameCursor - 1], &name[renameCursor],
                length - renameCursor + 1);
            renameCursor--;
        }
    } else if (action == UI_MODEL_RENAME_CLEAR) {
        name[0] = '\0';
        renameCursor = 0;
    } else if (action == UI_MODEL_RENAME_CURSOR_LEFT) {
        if (renameCursor > 0) renameCursor--;
    } else if (action == UI_MODEL_RENAME_CURSOR_RIGHT) {
        if (renameCursor < length) renameCursor++;
    } else return;
    redraw();
}

void adjustFourWs(int row, int direction) {
    FourWheelSteerConfig &config = workingModel.fourWheelSteer;
    if (row == 0) config.enabled = !config.enabled;
    else if (row == 1) {
        int mode = (int)config.mode + direction;
        if (mode < FOUR_WS_COUNTER_PHASE) mode = FOUR_WS_REAR_ONLY;
        if (mode > FOUR_WS_REAR_ONLY) mode = FOUR_WS_COUNTER_PHASE;
        config.mode = (FourWheelSteerMode)mode;
    } else if (row == 2) {
        workingModel.fourWsModeControlSlot = ControlAssignment_cycle(
            workingModel.fourWsModeControlSlot,
            CONTROL_ASSIGN_4WS_MODE,
            direction);
    } else if (row == 3 || row == 4) {
        uint8_t &channel = row == 3 ? config.frontChannel : config.rearChannel;
        int next = (int)channel + direction;
        if (next < 0) next = CRSF_CHANNEL_COUNT - 1;
        if (next >= CRSF_CHANNEL_COUNT) next = 0;
        channel = (uint8_t)next;
    } else if (row == 5) {
        config.rearRatePercent = (uint8_t)constrain(
            (int)config.rearRatePercent + direction * 5, 0, 100);
    }
    markSafetyCritical();
    redraw();
}

void activate(UiScreen screen, int row) {
    if (screen == SCREEN_ADV_DRIVE_PROFILES) {
        if (row == 0) {
            editProfileRow = 0;
            navigate(SCREEN_ADV_DRIVE_PROFILE_VALUE);
        } else if (row == 1) {
            workingModel.driveProfiles.activeProfile = editProfile;
            publish();
            ModelSignalProcessor_requestDynamicReset();
            redraw();
        } else if (row == 2) beginRename();
        else {
            editProfileRow = (uint8_t)row;
            navigate(SCREEN_ADV_DRIVE_PROFILE_VALUE);
        }
    } else if (screen == SCREEN_ADV_4WS) {
        adjustFourWs(row, 1);
    } else if (screen == SCREEN_ADV_DUAL_ESC) {
        if (row == 4 || row == 7) {
            editDualEscRow = (uint8_t)row;
            navigate(SCREEN_ADV_DUAL_ESC_VALUE);
        } else {
            adjustDualEsc(row, 1);
        }
    } else if (screen == SCREEN_ADV_THROTTLE_PUNCH) {
        if (row == 0) {
            adjustPunch(0, 1);
        } else {
            editPunchRow = (uint8_t)row;
            navigate(SCREEN_ADV_THROTTLE_PUNCH_VALUE);
        }
    } else if (screen == SCREEN_ADV_IDLE_UP_CUT) {
        if (row == 0 || row == 3) {
            adjustIdleUpCut(row, 1);
        } else if (row == 1 || row == 4) {
            editIdleUpRow = (uint8_t)row;
            navigate(SCREEN_ADV_IDLE_UP_CUT_VALUE);
        } else {
            adjustIdleUpCut(row, 1);
        }
    } else if (screen == SCREEN_ADV_DRAG_BRAKE) {
        if (row == 0) {
            adjustDragBrake(0, 1);
        } else {
            editDragBrakeRow = (uint8_t)row;
            navigate(SCREEN_ADV_DRAG_BRAKE_VALUE);
        }
    } else if (screen == SCREEN_ADV_SPEED_STEER) {
        if (row == 0) {
            adjustSpeedSteer(0, 1);
        } else {
            editSpeedSteerRow = (uint8_t)row;
            navigate(SCREEN_ADV_SPEED_STEER_VALUE);
        }
    } else if (screen == SCREEN_ADV_BRAKE_BIAS) {
        if (row == 0 || row == 1 || row == 2) {
            adjustBrakeBias(row, 1);
        } else {
            editBrakeBiasRow = (uint8_t)row;
            navigate(SCREEN_ADV_BRAKE_BIAS_VALUE);
        }
    } else if (screen == SCREEN_ADV_AUX_CONTROLS) {
        adjustAuxControls(row, 1);
    } else if (screen == SCREEN_ADV_CRUISE_CONTROL) {
        if (row == 0 || row == 2) {
            adjustCruise(row, 1);
        } else if (row == 1) {
            editCruiseRow = 1;
            navigate(SCREEN_ADV_CRUISE_CONTROL_VALUE);
        } else if (row == 3) {
            adjustCruise(3, 1);
        }
    } else if (screen == SCREEN_ADV_THERMAL_PROT) {
        if (row == 0) {
            adjustThermal(0, 1);
        } else {
            editThermalRow = (uint8_t)row;
            navigate(SCREEN_ADV_THERMAL_PROT_VALUE);
        }
    }
}

int itemCount(UiScreen screen) {
    if (screen == SCREEN_ADV_DRIVE_PROFILES) return 8;
    if (screen == SCREEN_ADV_4WS) return 6;
    if (screen == SCREEN_ADV_DUAL_ESC) return 8;
    if (screen == SCREEN_ADV_THROTTLE_PUNCH) return 4;
    if (screen == SCREEN_ADV_IDLE_UP_CUT) return 6;
    if (screen == SCREEN_ADV_DRAG_BRAKE) return 2;
    if (screen == SCREEN_ADV_SPEED_STEER) return 4;
    if (screen == SCREEN_ADV_BRAKE_BIAS) return 5;
    if (screen == SCREEN_ADV_AUX_CONTROLS) return 8;
    if (screen == SCREEN_ADV_CRUISE_CONTROL) return 4;
    if (screen == SCREEN_ADV_THERMAL_PROT) return 5;
    return 0;
}

}  // namespace

void SurfaceSetupEditor_begin(
    uint8_t modelIndex,
    SurfaceSetupEditor_NavigateFn navigateCallback,
    SurfaceSetupEditor_RedrawFn redrawCallback
) {
    activeModelIndex = modelIndex;
    navigateFn = navigateCallback;
    redrawFn = redrawCallback;
}

void SurfaceSetupEditor_setActiveModelIndex(uint8_t index) {
    activeModelIndex = index;
    loaded = false;
    dirty = false;
    safetyDirty = false;
}

bool SurfaceSetupEditor_ownsScreen(UiScreen screen) {
    return screen == SCREEN_ADV_DRIVE_PROFILES ||
        screen == SCREEN_ADV_DRIVE_PROFILE_VALUE ||
        screen == SCREEN_ADV_DRIVE_PROFILE_RENAME ||
        screen == SCREEN_ADV_4WS ||
        screen == SCREEN_ADV_DUAL_ESC ||
        screen == SCREEN_ADV_DUAL_ESC_VALUE ||
        screen == SCREEN_ADV_THROTTLE_PUNCH ||
        screen == SCREEN_ADV_THROTTLE_PUNCH_VALUE ||
        screen == SCREEN_ADV_IDLE_UP_CUT ||
        screen == SCREEN_ADV_IDLE_UP_CUT_VALUE ||
        screen == SCREEN_ADV_DRAG_BRAKE ||
        screen == SCREEN_ADV_DRAG_BRAKE_VALUE ||
        screen == SCREEN_ADV_SPEED_STEER ||
        screen == SCREEN_ADV_SPEED_STEER_VALUE ||
        screen == SCREEN_ADV_BRAKE_BIAS ||
        screen == SCREEN_ADV_BRAKE_BIAS_VALUE ||
        screen == SCREEN_ADV_AUX_CONTROLS ||
        screen == SCREEN_ADV_CRUISE_CONTROL ||
        screen == SCREEN_ADV_CRUISE_CONTROL_VALUE ||
        screen == SCREEN_ADV_THERMAL_PROT ||
        screen == SCREEN_ADV_THERMAL_PROT_VALUE;
}

bool SurfaceSetupEditor_openFromAdvancedList(int itemIndex) {
    if (itemIndex < 6 || itemIndex > 16) {
        return false;
    }
    lastAdvancedIndex = itemIndex;
    loadModel();
    selected = 0;
    if (itemIndex == 6) {
        editProfile = workingModel.driveProfiles.activeProfile <
            DRIVE_PROFILE_COUNT
            ? workingModel.driveProfiles.activeProfile
            : 0;
        navigate(SCREEN_ADV_DRIVE_PROFILES);
    } else if (itemIndex == 7) {
        navigate(SCREEN_ADV_4WS);
    } else if (itemIndex == 8) {
        navigate(SCREEN_ADV_DUAL_ESC);
    } else if (itemIndex == 9) {
        navigate(SCREEN_ADV_THROTTLE_PUNCH);
    } else if (itemIndex == 10) {
        navigate(SCREEN_ADV_IDLE_UP_CUT);
    } else if (itemIndex == 11) {
        navigate(SCREEN_ADV_DRAG_BRAKE);
    } else if (itemIndex == 12) {
        navigate(SCREEN_ADV_SPEED_STEER);
    } else if (itemIndex == 13) {
        navigate(SCREEN_ADV_BRAKE_BIAS);
    } else if (itemIndex == 14) {
        navigate(SCREEN_ADV_AUX_CONTROLS);
    } else if (itemIndex == 15) {
        navigate(SCREEN_ADV_CRUISE_CONTROL);
    } else if (itemIndex == 16) {
        navigate(SCREEN_ADV_THERMAL_PROT);
    }
    return true;
}

int SurfaceSetupEditor_lastAdvancedIndex() {
    return lastAdvancedIndex;
}

void SurfaceSetupEditor_render(UiScreen screen) {
    if (!loaded) loadModel();
    if (screen == SCREEN_ADV_DRIVE_PROFILES) {
        wrapSelection(8);
        SurfaceSetupView_showDriveModesTabbed(
            workingModel, editProfile, selected);
    } else if (screen == SCREEN_ADV_DRIVE_PROFILE_VALUE) {
        SurfaceSetupView_showProfileValue(workingModel, editProfile, editProfileRow);
    } else if (screen == SCREEN_ADV_DRIVE_PROFILE_RENAME) {
        SurfaceSetupView_showProfileRename(workingModel, editProfile, renameCursor);
    } else if (screen == SCREEN_ADV_4WS) {
        wrapSelection(6);
        SurfaceSetupView_showFourWheelSteer(workingModel, selected);
    } else if (screen == SCREEN_ADV_DUAL_ESC) {
        wrapSelection(8);
        SurfaceSetupView_showDualEsc(workingModel, selected);
    } else if (screen == SCREEN_ADV_DUAL_ESC_VALUE) {
        SurfaceSetupView_showDualEscValue(workingModel, editDualEscRow);
    } else if (screen == SCREEN_ADV_THROTTLE_PUNCH) {
        wrapSelection(4);
        SurfaceSetupView_showThrottlePunch(workingModel, selected);
    } else if (screen == SCREEN_ADV_THROTTLE_PUNCH_VALUE) {
        SurfaceSetupView_showThrottlePunchValue(workingModel, editPunchRow);
    } else if (screen == SCREEN_ADV_IDLE_UP_CUT) {
        wrapSelection(6);
        SurfaceSetupView_showIdleUpCut(workingModel, selected);
    } else if (screen == SCREEN_ADV_IDLE_UP_CUT_VALUE) {
        SurfaceSetupView_showIdleUpCutValue(workingModel, editIdleUpRow);
    } else if (screen == SCREEN_ADV_DRAG_BRAKE) {
        wrapSelection(2);
        SurfaceSetupView_showDragBrake(workingModel, selected);
    } else if (screen == SCREEN_ADV_DRAG_BRAKE_VALUE) {
        SurfaceSetupView_showDragBrakeValue(workingModel, editDragBrakeRow);
    } else if (screen == SCREEN_ADV_SPEED_STEER) {
        wrapSelection(4);
        SurfaceSetupView_showSpeedSteering(workingModel, selected);
    } else if (screen == SCREEN_ADV_SPEED_STEER_VALUE) {
        SurfaceSetupView_showSpeedSteeringValue(workingModel, editSpeedSteerRow);
    } else if (screen == SCREEN_ADV_BRAKE_BIAS) {
        wrapSelection(5);
        SurfaceSetupView_showBrakeBias(workingModel, selected);
    } else if (screen == SCREEN_ADV_BRAKE_BIAS_VALUE) {
        SurfaceSetupView_showBrakeBiasValue(workingModel, editBrakeBiasRow);
    } else if (screen == SCREEN_ADV_AUX_CONTROLS) {
        wrapSelection(8);
        SurfaceSetupView_showAuxControls(workingModel, selected);
    } else if (screen == SCREEN_ADV_CRUISE_CONTROL) {
        wrapSelection(4);
        SurfaceSetupView_showCruiseControl(workingModel, selected);
    } else if (screen == SCREEN_ADV_CRUISE_CONTROL_VALUE) {
        SurfaceSetupView_showCruiseControlValue(workingModel, editCruiseRow);
    } else if (screen == SCREEN_ADV_THERMAL_PROT) {
        wrapSelection(5);
        SurfaceSetupView_showThermalProtection(workingModel, selected);
    } else if (screen == SCREEN_ADV_THERMAL_PROT_VALUE) {
        SurfaceSetupView_showThermalProtectionValue(workingModel, editThermalRow);
    }
}

void SurfaceSetupEditor_handleBack(UiScreen screen) {
    if (screen == SCREEN_ADV_DRIVE_PROFILE_RENAME) {
        finishRename(false);
        return;
    }
    if (screen == SCREEN_ADV_DRIVE_PROFILE_VALUE) {
        selected = editProfileRow;
        navigate(SCREEN_ADV_DRIVE_PROFILES);
        return;
    }
    if (screen == SCREEN_ADV_DUAL_ESC_VALUE) {
        selected = editDualEscRow;
        navigate(SCREEN_ADV_DUAL_ESC);
        return;
    }
    if (screen == SCREEN_ADV_THROTTLE_PUNCH_VALUE) {
        selected = editPunchRow;
        navigate(SCREEN_ADV_THROTTLE_PUNCH);
        return;
    }
    if (screen == SCREEN_ADV_IDLE_UP_CUT_VALUE) {
        selected = editIdleUpRow;
        navigate(SCREEN_ADV_IDLE_UP_CUT);
        return;
    }
    if (screen == SCREEN_ADV_DRAG_BRAKE_VALUE) {
        selected = editDragBrakeRow;
        navigate(SCREEN_ADV_DRAG_BRAKE);
        return;
    }
    if (screen == SCREEN_ADV_SPEED_STEER_VALUE) {
        selected = editSpeedSteerRow;
        navigate(SCREEN_ADV_SPEED_STEER);
        return;
    }
    if (screen == SCREEN_ADV_BRAKE_BIAS_VALUE) {
        selected = editBrakeBiasRow;
        navigate(SCREEN_ADV_BRAKE_BIAS);
        return;
    }
    if (screen == SCREEN_ADV_CRUISE_CONTROL_VALUE) {
        selected = editCruiseRow;
        navigate(SCREEN_ADV_CRUISE_CONTROL);
        return;
    }
    if (screen == SCREEN_ADV_THERMAL_PROT_VALUE) {
        selected = editThermalRow;
        navigate(SCREEN_ADV_THERMAL_PROT);
        return;
    }
    if (!commit()) return;
    loaded = false;
    navigate(SCREEN_SETTINGS_ADVANCED);
}

void SurfaceSetupEditor_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
) {
    if (left) {
        SurfaceSetupEditor_handleBack(screen);
        return;
    }
    if (screen == SCREEN_ADV_DRIVE_PROFILE_RENAME) {
        if (mid) finishRename(true);
        return;
    }
    if (screen == SCREEN_ADV_DRIVE_PROFILE_VALUE) {
        if (up || right) adjustProfileValue(editProfileRow, 1);
        else if (down) adjustProfileValue(editProfileRow, -1);
        else if (mid) navigate(SCREEN_ADV_DRIVE_PROFILES);
        return;
    }
    if (screen == SCREEN_ADV_DUAL_ESC_VALUE) {
        if (up || right) adjustDualEscValue(editDualEscRow, 1);
        else if (down) adjustDualEscValue(editDualEscRow, -1);
        else if (mid) navigate(SCREEN_ADV_DUAL_ESC);
        return;
    }
    if (screen == SCREEN_ADV_THROTTLE_PUNCH_VALUE) {
        if (up || right) adjustPunchValue(editPunchRow, 1);
        else if (down) adjustPunchValue(editPunchRow, -1);
        else if (mid) navigate(SCREEN_ADV_THROTTLE_PUNCH);
        return;
    }
    if (screen == SCREEN_ADV_IDLE_UP_CUT_VALUE) {
        if (up || right) adjustIdleUpCutValue(editIdleUpRow, 1);
        else if (down) adjustIdleUpCutValue(editIdleUpRow, -1);
        else if (mid) navigate(SCREEN_ADV_IDLE_UP_CUT);
        return;
    }
    if (screen == SCREEN_ADV_DRAG_BRAKE_VALUE) {
        if (up || right) adjustDragBrakeValue(editDragBrakeRow, 1);
        else if (down) adjustDragBrakeValue(editDragBrakeRow, -1);
        else if (mid) navigate(SCREEN_ADV_DRAG_BRAKE);
        return;
    }
    if (screen == SCREEN_ADV_SPEED_STEER_VALUE) {
        if (up || right) adjustSpeedSteerValue(editSpeedSteerRow, 1);
        else if (down) adjustSpeedSteerValue(editSpeedSteerRow, -1);
        else if (mid) navigate(SCREEN_ADV_SPEED_STEER);
        return;
    }
    if (screen == SCREEN_ADV_BRAKE_BIAS_VALUE) {
        if (up || right) adjustBrakeBiasValue(editBrakeBiasRow, 1);
        else if (down) adjustBrakeBiasValue(editBrakeBiasRow, -1);
        else if (mid) navigate(SCREEN_ADV_BRAKE_BIAS);
        return;
    }
    if (screen == SCREEN_ADV_CRUISE_CONTROL_VALUE) {
        if (up || right) adjustCruiseValue(editCruiseRow, 1);
        else if (down) adjustCruiseValue(editCruiseRow, -1);
        else if (mid) navigate(SCREEN_ADV_CRUISE_CONTROL);
        return;
    }
    if (screen == SCREEN_ADV_THERMAL_PROT_VALUE) {
        if (up || right) adjustThermalValue(editThermalRow, 1);
        else if (down) adjustThermalValue(editThermalRow, -1);
        else if (mid) navigate(SCREEN_ADV_THERMAL_PROT);
        return;
    }
    if (screen == SCREEN_ADV_DRIVE_PROFILES && right) {
        editProfile = (editProfile + 1) % DRIVE_PROFILE_COUNT;
        redraw();
        return;
    }
    if (up) selected--;
    else if (down) selected++;
    else if (screen == SCREEN_ADV_4WS && right) {
        adjustFourWs(selected, 1);
        return;
    } else if (screen == SCREEN_ADV_DUAL_ESC && right) {
        if (selected == 4 || selected == 7) {
            editDualEscRow = (uint8_t)selected;
            navigate(SCREEN_ADV_DUAL_ESC_VALUE);
        } else {
            adjustDualEsc(selected, 1);
        }
        return;
    } else if (screen == SCREEN_ADV_THROTTLE_PUNCH && right) {
        if (selected == 0) {
            adjustPunch(0, 1);
        } else {
            editPunchRow = (uint8_t)selected;
            navigate(SCREEN_ADV_THROTTLE_PUNCH_VALUE);
        }
        return;
    } else if (screen == SCREEN_ADV_IDLE_UP_CUT && right) {
        if (selected == 0 || selected == 3) {
            adjustIdleUpCut(selected, 1);
        } else if (selected == 1 || selected == 4) {
            editIdleUpRow = (uint8_t)selected;
            navigate(SCREEN_ADV_IDLE_UP_CUT_VALUE);
        } else {
            adjustIdleUpCut(selected, 1);
        }
        return;
    } else if (screen == SCREEN_ADV_DRAG_BRAKE && right) {
        if (selected == 0) {
            adjustDragBrake(0, 1);
        } else {
            editDragBrakeRow = (uint8_t)selected;
            navigate(SCREEN_ADV_DRAG_BRAKE_VALUE);
        }
        return;
    } else if (screen == SCREEN_ADV_SPEED_STEER && right) {
        if (selected == 0) {
            adjustSpeedSteer(0, 1);
        } else {
            editSpeedSteerRow = (uint8_t)selected;
            navigate(SCREEN_ADV_SPEED_STEER_VALUE);
        }
        return;
    } else if (screen == SCREEN_ADV_BRAKE_BIAS && right) {
        if (selected == 0 || selected == 1 || selected == 2) {
            adjustBrakeBias(selected, 1);
        } else {
            editBrakeBiasRow = (uint8_t)selected;
            navigate(SCREEN_ADV_BRAKE_BIAS_VALUE);
        }
        return;
    } else if (screen == SCREEN_ADV_AUX_CONTROLS && right) {
        adjustAuxControls(selected, 1);
        return;
    } else if (screen == SCREEN_ADV_CRUISE_CONTROL && right) {
        if (selected == 0 || selected == 2 || selected == 3) {
            adjustCruise(selected, 1);
        } else if (selected == 1) {
            editCruiseRow = 1;
            navigate(SCREEN_ADV_CRUISE_CONTROL_VALUE);
        }
        return;
    } else if (screen == SCREEN_ADV_THERMAL_PROT && right) {
        if (selected == 0) {
            adjustThermal(0, 1);
        } else {
            editThermalRow = (uint8_t)selected;
            navigate(SCREEN_ADV_THERMAL_PROT_VALUE);
        }
        return;
    } else if (mid || right) {
        activate(screen, selected);
        return;
    } else return;
    wrapSelection(itemCount(screen));
    redraw();
}

void SurfaceSetupEditor_handleTouch(UiScreen screen, int itemOrAction) {
    if (screen == SCREEN_ADV_4WS &&
        itemOrAction >= UI_SURFACE_DROPDOWN_4WS_CONTROL_BASE &&
        itemOrAction < UI_SURFACE_DROPDOWN_4WS_CONTROL_BASE + 64) {
        workingModel.fourWsModeControlSlot = ControlAssignment_slotForOption(
            workingModel,
            CONTROL_ASSIGN_4WS_MODE,
            itemOrAction - UI_SURFACE_DROPDOWN_4WS_CONTROL_BASE);
        selected = 2;
        markSafetyCritical();
        redraw();
        return;
    }
    if (screen == SCREEN_ADV_4WS && itemOrAction == 2) {
        selected = 2;
        SurfaceSetupView_openFourWsControlDropdown();
        return;
    }
    if (screen == SCREEN_ADV_DUAL_ESC &&
        itemOrAction >= UI_SURFACE_DROPDOWN_DUAL_ESC_BIAS_BASE &&
        itemOrAction < UI_SURFACE_DROPDOWN_DUAL_ESC_BIAS_BASE + 64) {
        workingModel.dualEsc.biasControlSlot = ControlAssignment_slotForOption(
            workingModel,
            CONTROL_ASSIGN_DUAL_ESC_BIAS,
            itemOrAction - UI_SURFACE_DROPDOWN_DUAL_ESC_BIAS_BASE);
        selected = 5;
        markSafetyCritical();
        redraw();
        return;
    }
    if (screen == SCREEN_ADV_DUAL_ESC && itemOrAction == 5) {
        selected = 5;
        SurfaceSetupView_openDualEscBiasDropdown();
        return;
    }
    if (screen == SCREEN_ADV_DUAL_ESC &&
        itemOrAction >= UI_SURFACE_DROPDOWN_DUAL_ESC_DIG_BASE &&
        itemOrAction < UI_SURFACE_DROPDOWN_DUAL_ESC_DIG_BASE + 64) {
        workingModel.dualEsc.digControlSlot = ControlAssignment_slotForOption(
            workingModel,
            CONTROL_ASSIGN_DUAL_ESC_DIG,
            itemOrAction - UI_SURFACE_DROPDOWN_DUAL_ESC_DIG_BASE);
        selected = 6;
        markSafetyCritical();
        redraw();
        return;
    }
    if (screen == SCREEN_ADV_DUAL_ESC && itemOrAction == 6) {
        selected = 6;
        SurfaceSetupView_openDualEscDigDropdown();
        return;
    }
    if (screen == SCREEN_ADV_IDLE_UP_CUT &&
        itemOrAction >= UI_SURFACE_DROPDOWN_IDLE_UP_BASE &&
        itemOrAction < UI_SURFACE_DROPDOWN_IDLE_UP_BASE + 64) {
        workingModel.idleUp.controlSlot = ControlAssignment_slotForOption(
            workingModel,
            CONTROL_ASSIGN_IDLE_UP,
            itemOrAction - UI_SURFACE_DROPDOWN_IDLE_UP_BASE);
        selected = 2;
        markSafetyCritical();
        redraw();
        return;
    }
    if (screen == SCREEN_ADV_IDLE_UP_CUT && itemOrAction == 2) {
        selected = 2;
        SurfaceSetupView_openIdleUpDropdown();
        return;
    }
    if (screen == SCREEN_ADV_IDLE_UP_CUT &&
        itemOrAction >= UI_SURFACE_DROPDOWN_ENGINE_CUT_BASE &&
        itemOrAction < UI_SURFACE_DROPDOWN_ENGINE_CUT_BASE + 64) {
        workingModel.engineCut.controlSlot = ControlAssignment_slotForOption(
            workingModel,
            CONTROL_ASSIGN_ENGINE_CUT,
            itemOrAction - UI_SURFACE_DROPDOWN_ENGINE_CUT_BASE);
        selected = 5;
        markSafetyCritical();
        redraw();
        return;
    }
    if (screen == SCREEN_ADV_IDLE_UP_CUT && itemOrAction == 5) {
        selected = 5;
        SurfaceSetupView_openEngineCutDropdown();
        return;
    }
    if (screen == SCREEN_ADV_AUX_CONTROLS &&
        itemOrAction >= UI_SURFACE_WINCH_SPEED_1_BASE &&
        itemOrAction <= UI_SURFACE_WINCH_SPEED_1_BASE + 100) {
        workingModel.auxControl.winchSpeed1Percent = (uint8_t)constrain(
            itemOrAction - UI_SURFACE_WINCH_SPEED_1_BASE, 0, 100);
        selected = 2;
        markSafetyCritical();
        redraw();
        return;
    }
    if (screen == SCREEN_ADV_AUX_CONTROLS &&
        itemOrAction >= UI_SURFACE_WINCH_SPEED_2_BASE &&
        itemOrAction <= UI_SURFACE_WINCH_SPEED_2_BASE + 100) {
        workingModel.auxControl.winchSpeed2Percent = (uint8_t)constrain(
            itemOrAction - UI_SURFACE_WINCH_SPEED_2_BASE, 0, 100);
        selected = 3;
        markSafetyCritical();
        redraw();
        return;
    }
    if (screen == SCREEN_ADV_AUX_CONTROLS &&
        itemOrAction >= UI_SURFACE_DROPDOWN_WINCH_CONTROL_BASE &&
        itemOrAction < UI_SURFACE_DROPDOWN_WINCH_CONTROL_BASE + 64) {
        workingModel.auxControl.winchControlSlot = ControlAssignment_slotForOption(
            workingModel,
            CONTROL_ASSIGN_WINCH,
            itemOrAction - UI_SURFACE_DROPDOWN_WINCH_CONTROL_BASE);
        selected = 4;
        markSafetyCritical();
        redraw();
        return;
    }
    if (screen == SCREEN_ADV_AUX_CONTROLS && itemOrAction == 4) {
        selected = 4;
        SurfaceSetupView_openWinchDropdown();
        return;
    }
    if (screen == SCREEN_ADV_AUX_CONTROLS &&
        itemOrAction >= UI_SURFACE_DROPDOWN_LIGHTS_CONTROL_BASE &&
        itemOrAction < UI_SURFACE_DROPDOWN_LIGHTS_CONTROL_BASE + 64) {
        workingModel.auxControl.lightsControlSlot = ControlAssignment_slotForOption(
            workingModel,
            CONTROL_ASSIGN_LIGHTS,
            itemOrAction - UI_SURFACE_DROPDOWN_LIGHTS_CONTROL_BASE);
        selected = 7;
        markSafetyCritical();
        redraw();
        return;
    }
    if (screen == SCREEN_ADV_AUX_CONTROLS && itemOrAction == 7) {
        selected = 7;
        SurfaceSetupView_openLightsDropdown();
        return;
    }
    if (screen == SCREEN_ADV_DRIVE_PROFILES &&
        itemOrAction >= UI_SURFACE_DROPDOWN_DRIVE_CONTROL_BASE &&
        itemOrAction < UI_SURFACE_DROPDOWN_DRIVE_CONTROL_BASE + 64) {
        workingModel.driveModeControlSlot = ControlAssignment_slotForOption(
            workingModel,
            CONTROL_ASSIGN_DRIVE_MODE,
            itemOrAction - UI_SURFACE_DROPDOWN_DRIVE_CONTROL_BASE);
        selected = 0;
        markSafetyCritical();
        redraw();
        return;
    }
    if (screen == SCREEN_ADV_DRIVE_PROFILES && itemOrAction == 0) {
        selected = 0;
        SurfaceSetupView_openDriveControlDropdown();
        return;
    }
    if (screen == SCREEN_ADV_DRIVE_PROFILE_RENAME) {
        handleRenameAction(itemOrAction);
        return;
    }
    if (screen == SCREEN_ADV_DRIVE_PROFILE_VALUE) {
        if (itemOrAction == UI_VALUE_ACTION_DECREMENT) {
            adjustProfileValue(editProfileRow, -1);
        } else if (itemOrAction == UI_VALUE_ACTION_INCREMENT) {
            adjustProfileValue(editProfileRow, 1);
        } else if (itemOrAction == UI_VALUE_ACTION_SAVE) {
            navigate(SCREEN_ADV_DRIVE_PROFILES);
        }
        return;
    }
    if (screen == SCREEN_ADV_DUAL_ESC_VALUE) {
        if (itemOrAction == UI_VALUE_ACTION_DECREMENT) {
            adjustDualEscValue(editDualEscRow, -1);
        } else if (itemOrAction == UI_VALUE_ACTION_INCREMENT) {
            adjustDualEscValue(editDualEscRow, 1);
        } else if (itemOrAction == UI_VALUE_ACTION_SAVE) {
            navigate(SCREEN_ADV_DUAL_ESC);
        }
        return;
    }
    if (screen == SCREEN_ADV_THROTTLE_PUNCH_VALUE) {
        if (itemOrAction == UI_VALUE_ACTION_DECREMENT) {
            adjustPunchValue(editPunchRow, -1);
        } else if (itemOrAction == UI_VALUE_ACTION_INCREMENT) {
            adjustPunchValue(editPunchRow, 1);
        } else if (itemOrAction == UI_VALUE_ACTION_SAVE) {
            navigate(SCREEN_ADV_THROTTLE_PUNCH);
        }
        return;
    }
    if (screen == SCREEN_ADV_IDLE_UP_CUT_VALUE) {
        if (itemOrAction == UI_VALUE_ACTION_DECREMENT) {
            adjustIdleUpCutValue(editIdleUpRow, -1);
        } else if (itemOrAction == UI_VALUE_ACTION_INCREMENT) {
            adjustIdleUpCutValue(editIdleUpRow, 1);
        } else if (itemOrAction == UI_VALUE_ACTION_SAVE) {
            navigate(SCREEN_ADV_IDLE_UP_CUT);
        }
        return;
    }
    if (screen == SCREEN_ADV_DRAG_BRAKE_VALUE) {
        if (itemOrAction == UI_VALUE_ACTION_DECREMENT) {
            adjustDragBrakeValue(editDragBrakeRow, -1);
        } else if (itemOrAction == UI_VALUE_ACTION_INCREMENT) {
            adjustDragBrakeValue(editDragBrakeRow, 1);
        } else if (itemOrAction == UI_VALUE_ACTION_SAVE) {
            navigate(SCREEN_ADV_DRAG_BRAKE);
        }
        return;
    }
    if (screen == SCREEN_ADV_SPEED_STEER_VALUE) {
        if (itemOrAction == UI_VALUE_ACTION_DECREMENT) {
            adjustSpeedSteerValue(editSpeedSteerRow, -1);
        } else if (itemOrAction == UI_VALUE_ACTION_INCREMENT) {
            adjustSpeedSteerValue(editSpeedSteerRow, 1);
        } else if (itemOrAction == UI_VALUE_ACTION_SAVE) {
            navigate(SCREEN_ADV_SPEED_STEER);
        }
        return;
    }
    if (screen == SCREEN_ADV_BRAKE_BIAS_VALUE) {
        if (itemOrAction == UI_VALUE_ACTION_DECREMENT) {
            adjustBrakeBiasValue(editBrakeBiasRow, -1);
        } else if (itemOrAction == UI_VALUE_ACTION_INCREMENT) {
            adjustBrakeBiasValue(editBrakeBiasRow, 1);
        } else if (itemOrAction == UI_VALUE_ACTION_SAVE) {
            navigate(SCREEN_ADV_BRAKE_BIAS);
        }
        return;
    }
    if (screen == SCREEN_ADV_CRUISE_CONTROL &&
        itemOrAction >= UI_SURFACE_DROPDOWN_CRUISE_CONTROL_BASE &&
        itemOrAction < UI_SURFACE_DROPDOWN_CRUISE_CONTROL_BASE + 64) {
        workingModel.cruiseControl.controlSlot = ControlAssignment_slotForOption(
            workingModel,
            CONTROL_ASSIGN_CRUISE_CONTROL,
            itemOrAction - UI_SURFACE_DROPDOWN_CRUISE_CONTROL_BASE);
        selected = 3;
        markSafetyCritical();
        redraw();
        return;
    }
    if (screen == SCREEN_ADV_CRUISE_CONTROL && itemOrAction == 3) {
        selected = 3;
        SurfaceSetupView_openCruiseControlDropdown();
        return;
    }
    if (screen == SCREEN_ADV_CRUISE_CONTROL_VALUE) {
        if (itemOrAction == UI_VALUE_ACTION_DECREMENT) {
            adjustCruiseValue(editCruiseRow, -1);
        } else if (itemOrAction == UI_VALUE_ACTION_INCREMENT) {
            adjustCruiseValue(editCruiseRow, 1);
        } else if (itemOrAction == UI_VALUE_ACTION_SAVE) {
            navigate(SCREEN_ADV_CRUISE_CONTROL);
        }
        return;
    }
    if (screen == SCREEN_ADV_THERMAL_PROT_VALUE) {
        if (itemOrAction == UI_VALUE_ACTION_DECREMENT) {
            adjustThermalValue(editThermalRow, -1);
        } else if (itemOrAction == UI_VALUE_ACTION_INCREMENT) {
            adjustThermalValue(editThermalRow, 1);
        } else if (itemOrAction == UI_VALUE_ACTION_SAVE) {
            navigate(SCREEN_ADV_THERMAL_PROT);
        }
        return;
    }
    if (screen == SCREEN_ADV_DRIVE_PROFILES &&
        itemOrAction >= UI_TABBED_MENU_ACTION_TAB_BASE &&
        itemOrAction < UI_TABBED_MENU_ACTION_TAB_BASE +
            DRIVE_PROFILE_COUNT) {
        editProfile = (uint8_t)(
            itemOrAction - UI_TABBED_MENU_ACTION_TAB_BASE);
        selected = 0;
        redraw();
        return;
    }
    if (itemOrAction == UI_GLOBAL_ACTION_SAVE) {
        SurfaceSetupEditor_handleBack(screen);
        return;
    }
    const int count = itemCount(screen);
    if (itemOrAction < 0 || itemOrAction >= count) return;
    selected = itemOrAction;
    activate(screen, selected);
}

void SurfaceSetupEditor_handleFocus(UiScreen screen, int itemIndex) {
    const int count = itemCount(screen);
    if (itemIndex >= 0 && itemIndex < count) selected = itemIndex;
}
