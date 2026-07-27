// ==========================================================
// BasicSettingsEditor.cpp
//
// Brief: Everything under the "Basic Settings" menu -- the
// per-channel editors (Reverse, End Points, Trim, DR / Expo,
// Channel Map) and the stick calibration wizard. Extracted out of
// MenuManager.cpp (where this was originally built as part of
// Stage 2) once that file had grown to ~1500 lines, to keep both
// files closer to a manageable size per the project's own guidance
// against monolithic files.
//
// See BasicSettingsEditor.h for the full interface contract this
// file has with MenuManager.cpp -- in short, MenuManager.cpp calls
// in at three points (render / handleEnterFromBasicList / handleInput
// / handleBack), and this file calls back out through two small
// function pointers (set screen, redraw) registered once via
// BasicSettingsEditor_begin, rather than #including MenuManager.h
// directly and creating a circular dependency.
// ==========================================================

#include "BasicSettingsEditor.h"
#include "BasicSettingsView.h"

#include <string.h>

#include "Config.h"
#include "ControlRouter.h"
#include "Debug.h"
#include "InputManager.h"
#include "InputMapEditor.h"
#include "RadioInputMap.h"
#include "UiGlobalActions.h"
#include "UiExpoEditorView.h"
#include "UiChannelEditorView.h"
#include "UiManager.h"
#include "ModelManager.h"
#include "SharedState.h"

// ==========================================================
// CALLBACKS INTO MenuManager.cpp
// ==========================================================

static BasicSettingsEditor_SetScreenFn setScreen = nullptr;
static BasicSettingsEditor_RedrawFn redraw = nullptr;

// ==========================================================
// BASIC SETTINGS EDITOR STATE
//
// Reverse uses a compact all-channel overview. End Points, Trim, Channel Map,
// and DR / Expo keep CH1-CH16 visible beside the active editor, avoiding a
// separate channel-pick screen for normal touch operation.
//
// Edits happen on `workingModel`, an in-RAM copy of the active model. Child
// pages never write NVS; the complete setting flow commits once on exit and
// only when a value was actually changed.
// ==========================================================

static BasicEditKind pendingBasicEdit = BASIC_EDIT_NONE;

// 0-based while picking (0..CRSF_CHANNEL_COUNT-1); mirrors the
// existing 0-based `model.channels[i]` indexing used throughout
// ChannelManager, so no off-by-one translation is needed when an
// edit writes back into workingModel.channels[editingChannel].
static int editingChannel = 0;

// Which sub-field of an in-progress Endpoints edit (min/mid/max) is
// currently selected, since Endpoints edits three values on one
// screen rather than one value like the other editors.
static int endpointSubField = 0; // 0=min, 1=mid, 2=max
static bool channelEditorChannelFocused = true;
static int deadZoneSubField = 0; // 0=steering, 1=throttle
// Physical navigation cycles between channel selection, DR adjustment, and
// Expo adjustment. Touch can select any of the three areas directly.
static int drExpoPhysicalTarget = 0; // 0=channel, 1=DR, 2=Expo
static bool editingDrRate = true;

// Working copy of the model being edited. Loaded fresh from
// SharedState when a Basic Settings edit flow begins, and only
// ever written back via commitWorkingModel() on explicit confirm.
static ModelConfig workingModel;
static bool workingModelLoaded = false;
static bool workingModelDirty = false;

// The model index currently active, needed so commitWorkingModel()
// saves back to the right NVS slot. Set from
// BasicSettingsEditor_begin's caller context -- see
// BasicSettingsEditor_setActiveModelIndex below, called by
// MenuManager.cpp whenever ITS OWN activeModelIndex changes (model
// select, boot), so this file always agrees with MenuManager.cpp
// about which model is active without needing to read a shared
// global directly (avoiding the same circular-include problem the
// screen-transition callbacks solve).
static uint8_t activeModelIndexForEdits = 1;

// ==========================================================
// STICK CALIBRATION WIZARD STATE
//
// Structurally different from the per-channel editors: this is a
// guided capture, not a stored-value editor. Steps through
// steering min -> center -> max, then throttle min -> center -> max,
// sampling the live (unsmoothed) analog reading at each MID press.
// ==========================================================

static CalibrationStep calibrationStep = CAL_STEP_STEERING_MIN;
static StickCalibration calibrationWorking;
static StickCalibration calibrationSaved;
static RadioControlSettings workingRadioControls;
static bool workingRadioControlsDirty = false;

// Capture order:
// 0=steering left, 1=steering center, 2=steering right,
// 3=throttle reverse, 4=throttle center, 5=throttle forward.
static bool calibrationCaptured[6] = {
    false, false, false, false, false, false
};

static bool calibrationValidationError = false;
static bool calibrationJustFinished = false;

// Calibration follows the transmitter-wide AUX input roles. Output-channel
// order is intentionally unrelated and can vary per model.
// ==========================================================
// LIFECYCLE
// ==========================================================

void BasicSettingsEditor_begin(
    BasicSettingsEditor_SetScreenFn setScreenFn,
    BasicSettingsEditor_RedrawFn redrawFn
) {
    setScreen = setScreenFn;
    redraw = redrawFn;

    pendingBasicEdit = BASIC_EDIT_NONE;
    editingChannel = 0;
    endpointSubField = 0;
    channelEditorChannelFocused = true;
    deadZoneSubField = 0;
    drExpoPhysicalTarget = 0;
    editingDrRate = true;
    workingModelLoaded = false;
    workingModelDirty = false;
    workingRadioControlsDirty = false;
    calibrationStep = CAL_STEP_STEERING_MIN;
    calibrationSaved = SharedState_defaultCalibration();
    calibrationWorking = calibrationSaved;
    memset(calibrationCaptured, 0, sizeof(calibrationCaptured));
    calibrationValidationError = false;
    workingRadioControls = ModelManager_getRadioControlSettings();
    InputMapEditor_begin(setScreenFn, redrawFn);

    DEBUG_PRINTLN("[SYSTEM] BasicSettingsEditor ready");
}

void BasicSettingsEditor_setActiveModelIndex(uint8_t index) {
    activeModelIndexForEdits = index;
    workingModelLoaded = false;
    workingModelDirty = false;
}

bool BasicSettingsEditor_ownsScreen(UiScreen screen) {
    if (InputMapEditor_ownsScreen(screen)) return true;
    switch (screen) {
        case SCREEN_BASIC_CHANNEL_PICK:
        case SCREEN_BASIC_EDIT_REVERSE:
        case SCREEN_BASIC_EDIT_ENDPOINTS:
        case SCREEN_BASIC_EDIT_TRIM:
        case SCREEN_BASIC_EDIT_EXPO:
        case SCREEN_BASIC_EDIT_RATE:
        case SCREEN_BASIC_EDIT_CHANNEL_MAP:
        case SCREEN_BASIC_CALIBRATION:
        case SCREEN_BASIC_DEAD_ZONE:
            return true;
        default:
            return false;
    }
}

static void resetCalibrationCaptures(bool showValidationError) {
    calibrationStep = CAL_STEP_STEERING_MIN;
    calibrationWorking = calibrationSaved;
    memset(calibrationCaptured, 0, sizeof(calibrationCaptured));
    calibrationValidationError = showValidationError;
}

static bool beginCalibrationWizard() {
    workingModelLoaded = false;
    workingRadioControls = ModelManager_getRadioControlSettings();
    calibrationSaved = SharedState_defaultCalibration();
    const int8_t steeringSlot = RadioInputMap_findFunction(
        workingRadioControls,
        RADIO_INPUT_STEERING
    );
    const int8_t throttleSlot = RadioInputMap_findFunction(
        workingRadioControls,
        RADIO_INPUT_THROTTLE
    );
    if (steeringSlot >= 0) {
        const RadioInputSlotSettings &input =
            workingRadioControls.inputs[steeringSlot];
        calibrationSaved.steering_min = input.minimum;
        calibrationSaved.steering_center = input.center;
        calibrationSaved.steering_max = input.maximum;
    }
    if (throttleSlot >= 0) {
        const RadioInputSlotSettings &input =
            workingRadioControls.inputs[throttleSlot];
        calibrationSaved.throttle_min = input.minimum;
        calibrationSaved.throttle_center = input.center;
        calibrationSaved.throttle_max = input.maximum;
    }
    const bool ready = steeringSlot >= 0 && throttleSlot >= 0;
    resetCalibrationCaptures(!ready);
    return ready;
}

static int currentCalibrationLiveValue(const InputSnapshot &inputs) {
    switch (calibrationStep) {
        case CAL_STEP_STEERING_MIN:
        case CAL_STEP_STEERING_CENTER:
        case CAL_STEP_STEERING_MAX:
            return ControlRouter_rawForFunction(
                inputs,
                workingRadioControls,
                RADIO_INPUT_STEERING
            );

        case CAL_STEP_THROTTLE_MIN:
        case CAL_STEP_THROTTLE_CENTER:
        case CAL_STEP_THROTTLE_MAX:
            return ControlRouter_rawForFunction(
                inputs,
                workingRadioControls,
                RADIO_INPUT_THROTTLE
            );

        default:
            return 0;
    }
}

// ==========================================================
// WORKING MODEL LIFECYCLE
// ==========================================================

// Loads workingModel fresh from SharedState. Called once when a
// Basic Settings edit flow starts (entering SCREEN_BASIC_CHANNEL_PICK
// from SCREEN_SETTINGS_BASIC), not on every screen redraw, so
// in-progress edits aren't silently reloaded/discarded by a redraw.
static void loadWorkingModelIfNeeded() {
    if (workingModelLoaded) return;

    uint8_t idx;
    if (SharedState_getActiveModel(workingModel, idx)) {
        workingModelLoaded = true;
    } else {
        // Extremely unlikely (SharedState always holds at least a
        // compiled-in default), but fail safe rather than edit
        // uninitialized memory if it ever happens.
        workingModel = ModelManager_createDefaultModel(activeModelIndexForEdits);
        workingModelLoaded = true;
    }
    workingModelDirty = false;
}

// Persists workingModel to NVS and makes it the live active model,
// then clears the "loaded" flag so the next edit flow starts from a
// fresh read. This is the only place this file writes to storage.
static void commitWorkingModel() {
    if (workingModelDirty) {
        ModelManager_saveModelToStorage(activeModelIndexForEdits, workingModel);
        SharedState_setActiveModel(workingModel, activeModelIndexForEdits);
    }
    workingModelLoaded = false;
    workingModelDirty = false;
}

// ==========================================================
// RENDER FUNCTIONS
// ==========================================================

static void showChannelPick() {
    loadWorkingModelIfNeeded();
    BasicSettingsView_showChannelPick(
        pendingBasicEdit,
        workingModel,
        editingChannel
    );
}

static void showEditReverse() {
    BasicSettingsView_showReverse(
        workingModel.channels[editingChannel],
        editingChannel
    );
}

static void showEditEndpoints() {
    BasicSettingsView_showEndpoints(
        workingModel.channels[editingChannel],
        editingChannel,
        endpointSubField,
        channelEditorChannelFocused
    );
}

static void showEditTrim() {
    BasicSettingsView_showTrim(
        workingModel.channels[editingChannel],
        editingChannel,
        channelEditorChannelFocused
    );
}

static void showEditExpo() {
    BasicSettingsView_showDrExpo(
        workingModel,
        editingChannel,
        editingDrRate
    );
}

static void showEditRate() {
    // Kept for compatibility with an in-flight legacy screen transition.
    // New navigation always uses the combined DR / Expo screen.
    editingDrRate = true;
    showEditExpo();
}

static void showEditChannelMap() {
    BasicSettingsView_showChannelMap(
        workingModel.channels[editingChannel],
        editingChannel
    );
}

static void showDeadZoneEditor() {
    BasicSettingsView_showDeadZone(workingRadioControls, deadZoneSubField);
}

static void showCalibrationWizard() {
    InputSnapshot inputs;
    InputManager_readRadioInputs(workingRadioControls, inputs);
    BasicSettingsView_showCalibration(
        calibrationStep,
        calibrationWorking,
        calibrationCaptured,
        calibrationValidationError,
        currentCalibrationLiveValue(inputs)
    );
}

void BasicSettingsEditor_render(UiScreen currentScreen) {
    if (InputMapEditor_ownsScreen(currentScreen)) {
        InputMapEditor_render(currentScreen);
        return;
    }
    switch (currentScreen) {
        case SCREEN_BASIC_CHANNEL_PICK:   showChannelPick();     break;
        case SCREEN_BASIC_EDIT_REVERSE:   showEditReverse();     break;
        case SCREEN_BASIC_EDIT_ENDPOINTS: showEditEndpoints();   break;
        case SCREEN_BASIC_EDIT_TRIM:      showEditTrim();        break;
        case SCREEN_BASIC_EDIT_EXPO:      showEditExpo();        break;
        case SCREEN_BASIC_EDIT_RATE:      showEditRate();        break;
        case SCREEN_BASIC_EDIT_CHANNEL_MAP: showEditChannelMap(); break;
        case SCREEN_BASIC_CALIBRATION:    showCalibrationWizard(); break;
        case SCREEN_BASIC_DEAD_ZONE:      showDeadZoneEditor(); break;
        default:
            // Not one of ours -- BasicSettingsEditor_ownsScreen()
            // should have been checked by the caller before calling
            // this. Nothing to render.
            break;
    }
}

// ==========================================================
// ENTRY FROM THE BASIC SETTINGS LIST
// ==========================================================

void BasicSettingsEditor_handleEnterFromBasicList(int selectedIndex) {
    if (selectedIndex == 4) {
        InputMapEditor_open();
        return;
    }

    if (selectedIndex == 5) {
        deadZoneSubField = 0;
        workingRadioControls = ModelManager_getRadioControlSettings();
        workingRadioControlsDirty = false;
        setScreen(SCREEN_BASIC_DEAD_ZONE);
        redraw();
        return;
    }

    if (selectedIndex == 6) {
        if (!beginCalibrationWizard()) {
            InputMapEditor_open();
            return;
        }
        setScreen(SCREEN_BASIC_CALIBRATION);
        redraw();
        return;
    }

    if (selectedIndex == 3) {
        pendingBasicEdit = BASIC_EDIT_EXPO;
        editingChannel = 0;
        editingDrRate = true;
        drExpoPhysicalTarget = 0;
        loadWorkingModelIfNeeded();
        setScreen(SCREEN_BASIC_EDIT_EXPO);
        redraw();
        return;
    }

    static const BasicEditKind kindForIndex[] = {
        BASIC_EDIT_REVERSE,      // 0
        BASIC_EDIT_ENDPOINTS,    // 1
        BASIC_EDIT_TRIM          // 2
    };

    if (selectedIndex < 0 || selectedIndex >= (int)(sizeof(kindForIndex) / sizeof(kindForIndex[0]))) {
        // Defensive: selectedIndex should never be out of range here
        // since MenuManager.cpp's currentListCount() bounds it to
        // basicItems' entries, but a stale index must never index
        // an out-of-bounds array on an embedded target.
        return;
    }

    pendingBasicEdit = kindForIndex[selectedIndex];
    editingChannel = 0;
    endpointSubField = 0;
    channelEditorChannelFocused = true;
    if (pendingBasicEdit == BASIC_EDIT_REVERSE) {
        setScreen(SCREEN_BASIC_CHANNEL_PICK);
    } else {
        loadWorkingModelIfNeeded();
        setScreen(
            pendingBasicEdit == BASIC_EDIT_ENDPOINTS
                ? SCREEN_BASIC_EDIT_ENDPOINTS
                : SCREEN_BASIC_EDIT_TRIM
        );
    }
    redraw();
}

// ==========================================================
// INPUT HANDLING
// ==========================================================

// Retained for the compact Reverse flow and legacy screen compatibility.
static void confirmCurrentEdit() {
    endpointSubField = 0;
    setScreen(SCREEN_BASIC_CHANNEL_PICK);
    redraw();
}

static void saveInlineReverseList() {
    commitWorkingModel();
    pendingBasicEdit = BASIC_EDIT_NONE;
    setScreen(SCREEN_SETTINGS_BASIC);
    redraw();
}

static void openPendingEditor() {
    switch (pendingBasicEdit) {
        case BASIC_EDIT_REVERSE:     setScreen(SCREEN_BASIC_EDIT_REVERSE); break;
        case BASIC_EDIT_ENDPOINTS:   setScreen(SCREEN_BASIC_EDIT_ENDPOINTS); break;
        case BASIC_EDIT_TRIM:        setScreen(SCREEN_BASIC_EDIT_TRIM); break;
        case BASIC_EDIT_EXPO:        setScreen(SCREEN_BASIC_EDIT_EXPO); break;
        case BASIC_EDIT_RATE:        setScreen(SCREEN_BASIC_EDIT_RATE); break;
        case BASIC_EDIT_CHANNEL_MAP: setScreen(SCREEN_BASIC_EDIT_CHANNEL_MAP); break;
        default:
            setScreen(SCREEN_SETTINGS_BASIC);
            break;
    }
    endpointSubField = 0;
    redraw();
}

static void adjustDrExpoValue(int direction) {
    ChannelConfig &channel = workingModel.channels[editingChannel];
    if (editingDrRate) {
        channel.rate = (uint8_t)constrain(
            (int)channel.rate + direction,
            0,
            100
        );
    } else {
        channel.expo = (int8_t)constrain(
            (int)channel.expo + direction,
            0,
            100
        );
    }
    workingModelDirty = true;
}

static void saveDrExpo() {
    commitWorkingModel();
    pendingBasicEdit = BASIC_EDIT_NONE;
    drExpoPhysicalTarget = 0;
    setScreen(SCREEN_SETTINGS_BASIC);
    redraw();
}

void BasicSettingsEditor_handleInput(
    UiScreen currentScreen,
    bool up,
    bool down,
    bool left,
    bool right,
    bool mid
) {
    // `left` is not handled here. MenuManager.cpp's
    // handlePageNavigation() already consumes left as global "back"
    // and calls BasicSettingsEditor_handleBack() before this
    // function is ever reached -- see MenuManager.cpp's goBack()
    // dispatch. Kept as a parameter for interface symmetry with
    // InputManager's up/down/left/right/mid shape.
    (void)left;

    if (InputMapEditor_ownsScreen(currentScreen)) {
        InputMapEditor_handleInput(currentScreen, up, down, right, mid);
        return;
    }

    if (currentScreen == SCREEN_BASIC_CHANNEL_PICK) {
        if (up) {
            if (editingChannel <= 0) {
                editingChannel = CRSF_CHANNEL_COUNT - 1;
            } else {
                editingChannel--;
            }
            redraw();
        }

        if (down) {
            editingChannel++;
            if (editingChannel >= CRSF_CHANNEL_COUNT) {
                editingChannel = 0;
            }
            redraw();
        }

        if (pendingBasicEdit == BASIC_EDIT_REVERSE) {
            if (mid) {
                workingModel.channels[editingChannel].reversed =
                    !workingModel.channels[editingChannel].reversed;
                workingModelDirty = true;
                redraw();
            } else if (right) {
                saveInlineReverseList();
            }
        } else if (mid || right) {
            openPendingEditor();
        }

        return;
    }

    if (currentScreen == SCREEN_BASIC_EDIT_REVERSE) {
        if (up || down) {
            workingModel.channels[editingChannel].reversed =
                !workingModel.channels[editingChannel].reversed;
            workingModelDirty = true;
            redraw();
        }

        if (mid) {
            confirmCurrentEdit();
        }

        return;
    }

    if (currentScreen == SCREEN_BASIC_EDIT_ENDPOINTS) {
        ChannelConfig &cfg = workingModel.channels[editingChannel];

        if (right) {
            if (channelEditorChannelFocused) {
                channelEditorChannelFocused = false;
                endpointSubField = 0;
            } else if (endpointSubField < 2) {
                endpointSubField++;
            } else {
                channelEditorChannelFocused = true;
            }
            redraw();
            return;
        }

        if (up || down) {
            if (channelEditorChannelFocused) {
                editingChannel += up ? 1 : -1;
                if (editingChannel < 0) editingChannel = CRSF_CHANNEL_COUNT - 1;
                if (editingChannel >= CRSF_CHANNEL_COUNT) editingChannel = 0;
                redraw();
                return;
            }
            int step = up ? 5 : -5;

            // Keep min < mid < max with a minimum separation, so a
            // saved endpoint set can never invert or collapse the
            // channel's range (see denormalizeCrsf in
            // ChannelManager.cpp, which assumes mid < max and
            // min < mid for its map() calls -- violating that
            // silently produces inverted/garbage channel output,
            // not a caught error).
            const uint16_t kMinSeparation = 10;

            if (endpointSubField == 0) {
                int32_t newVal = (int32_t)cfg.minOut + step;
                if (newVal < CRSF_CHANNEL_MIN) newVal = CRSF_CHANNEL_MIN;
                if (newVal > (int32_t)cfg.midOut - kMinSeparation) {
                    newVal = (int32_t)cfg.midOut - kMinSeparation;
                }
                cfg.minOut = (uint16_t)newVal;
            } else if (endpointSubField == 1) {
                int32_t newVal = (int32_t)cfg.midOut + step;
                if (newVal < (int32_t)cfg.minOut + kMinSeparation) {
                    newVal = (int32_t)cfg.minOut + kMinSeparation;
                }
                if (newVal > (int32_t)cfg.maxOut - kMinSeparation) {
                    newVal = (int32_t)cfg.maxOut - kMinSeparation;
                }
                cfg.midOut = (uint16_t)newVal;
            } else {
                int32_t newVal = (int32_t)cfg.maxOut + step;
                if (newVal > CRSF_CHANNEL_MAX) newVal = CRSF_CHANNEL_MAX;
                if (newVal < (int32_t)cfg.midOut + kMinSeparation) {
                    newVal = (int32_t)cfg.midOut + kMinSeparation;
                }
                cfg.maxOut = (uint16_t)newVal;
            }

            workingModelDirty = true;
            redraw();
            return;
        }

        if (mid) {
            commitWorkingModel();
            pendingBasicEdit = BASIC_EDIT_NONE;
            channelEditorChannelFocused = true;
            setScreen(SCREEN_SETTINGS_BASIC);
            redraw();
        }

        return;
    }

    if (currentScreen == SCREEN_BASIC_EDIT_TRIM) {
        ChannelConfig &cfg = workingModel.channels[editingChannel];

        if (right) {
            channelEditorChannelFocused = !channelEditorChannelFocused;
            redraw();
            return;
        }

        if (up || down) {
            if (channelEditorChannelFocused) {
                editingChannel += up ? 1 : -1;
                if (editingChannel < 0) editingChannel = CRSF_CHANNEL_COUNT - 1;
                if (editingChannel >= CRSF_CHANNEL_COUNT) editingChannel = 0;
                redraw();
                return;
            }
            int32_t newVal = (int32_t)cfg.trim + (up ? 1 : -1);
            newVal = constrain(newVal, -100, 100);
            cfg.trim = (int8_t)newVal;
            workingModelDirty = true;
            redraw();
        }

        if (mid) {
            commitWorkingModel();
            pendingBasicEdit = BASIC_EDIT_NONE;
            channelEditorChannelFocused = true;
            setScreen(SCREEN_SETTINGS_BASIC);
            redraw();
        }

        return;
    }

    if (currentScreen == SCREEN_BASIC_EDIT_EXPO) {
        if (right) {
            drExpoPhysicalTarget = (drExpoPhysicalTarget + 1) % 3;
            if (drExpoPhysicalTarget == 1) editingDrRate = true;
            else if (drExpoPhysicalTarget == 2) editingDrRate = false;
            redraw();
            return;
        }

        if (up || down) {
            const int direction = up ? 1 : -1;
            if (drExpoPhysicalTarget == 0) {
                editingChannel += direction;
                if (editingChannel < 0) editingChannel = CRSF_CHANNEL_COUNT - 1;
                if (editingChannel >= CRSF_CHANNEL_COUNT) editingChannel = 0;
            } else {
                adjustDrExpoValue(direction);
            }
            redraw();
        }

        if (mid) {
            saveDrExpo();
        }

        return;
    }

    if (currentScreen == SCREEN_BASIC_EDIT_RATE) {
        ChannelConfig &cfg = workingModel.channels[editingChannel];

        if (up || down) {
            int32_t newVal = (int32_t)cfg.rate + (up ? 1 : -1);
            newVal = constrain(newVal, 0, 100);
            cfg.rate = (uint8_t)newVal;
            workingModelDirty = true;
            redraw();
        }

        if (mid) {
            confirmCurrentEdit();
        }

        return;
    }

    if (currentScreen == SCREEN_BASIC_EDIT_CHANNEL_MAP) {
        ChannelConfig &cfg = workingModel.channels[editingChannel];

        if (up || down) {
            int next = (int)cfg.source + (up ? 1 : -1);
            const int kSourceCount = (int)SRC_LOGICAL_MIX + 1;
            if (next < 0) next = kSourceCount - 1;
            if (next >= kSourceCount) next = 0;
            cfg.source = (ChannelSource)next;
            workingModelDirty = true;
            redraw();
        }

        if (mid) {
            confirmCurrentEdit();
        }

        return;
    }

    if (currentScreen == SCREEN_BASIC_DEAD_ZONE) {
        if (right) {
            deadZoneSubField = deadZoneSubField == 0 ? 1 : 0;
            redraw();
            return;
        }

        if (up || down) {
            const RadioInputFunction role = deadZoneSubField == 0
                ? RADIO_INPUT_STEERING
                : RADIO_INPUT_THROTTLE;
            const int8_t slot = RadioInputMap_findFunction(
                workingRadioControls,
                role
            );
            if (slot < 0) return;
            uint8_t &value = workingRadioControls.inputs[slot].deadZonePercent;

            int next = (int)value + (up ? 1 : -1);
            value = (uint8_t)constrain(next, 0, 20);
            workingRadioControlsDirty = true;
            redraw();
            return;
        }

        if (mid) {
            if (workingRadioControlsDirty) {
                ModelManager_saveRadioControlSettings(workingRadioControls);
                workingRadioControlsDirty = false;
            }
            setScreen(SCREEN_SETTINGS_BASIC);
            redraw();
        }

        return;
    }

    if (currentScreen == SCREEN_BASIC_CALIBRATION) {
        if (mid) {
            InputSnapshot inputs;
            InputManager_readRadioInputs(workingRadioControls, inputs);

            const int steeringControlRaw = ControlRouter_rawForFunction(
                inputs,
                workingRadioControls,
                RADIO_INPUT_STEERING
            );

            const int throttleControlRaw = ControlRouter_rawForFunction(
                inputs,
                workingRadioControls,
                RADIO_INPUT_THROTTLE
            );

            switch (calibrationStep) {
                case CAL_STEP_STEERING_MIN:
                    calibrationWorking.steering_min = steeringControlRaw;
                    calibrationCaptured[0] = true;
                    calibrationValidationError = false;
                    calibrationStep = CAL_STEP_STEERING_CENTER;
                    break;

                case CAL_STEP_STEERING_CENTER:
                    calibrationWorking.steering_center = steeringControlRaw;
                    calibrationCaptured[1] = true;
                    calibrationStep = CAL_STEP_STEERING_MAX;
                    break;

                case CAL_STEP_STEERING_MAX:
                    calibrationWorking.steering_max = steeringControlRaw;
                    calibrationCaptured[2] = true;
                    calibrationStep = CAL_STEP_THROTTLE_MIN;
                    break;

                case CAL_STEP_THROTTLE_MIN:
                    calibrationWorking.throttle_min = throttleControlRaw;
                    calibrationCaptured[3] = true;
                    calibrationStep = CAL_STEP_THROTTLE_CENTER;
                    break;

                case CAL_STEP_THROTTLE_CENTER:
                    calibrationWorking.throttle_center = throttleControlRaw;
                    calibrationCaptured[4] = true;
                    calibrationStep = CAL_STEP_THROTTLE_MAX;
                    break;

                case CAL_STEP_THROTTLE_MAX:
                    calibrationWorking.throttle_max = throttleControlRaw;
                    calibrationCaptured[5] = true;
                    calibrationStep = CAL_STEP_DONE;
                    break;

                case CAL_STEP_DONE: {
                    // Keep physical capture direction separate from
                    // numerical storage order. Pot wiring may make
                    // LEFT/FORWARD numerically larger or smaller.
                    StickCalibration candidate = calibrationWorking;

                    const int steeringA = calibrationWorking.steering_min;
                    const int steeringB = calibrationWorking.steering_max;

                    candidate.steering_min =
                        (steeringA < steeringB) ? steeringA : steeringB;
                    candidate.steering_max =
                        (steeringA > steeringB) ? steeringA : steeringB;

                    const int throttleA = calibrationWorking.throttle_min;
                    const int throttleB = calibrationWorking.throttle_max;

                    candidate.throttle_min =
                        (throttleA < throttleB) ? throttleA : throttleB;
                    candidate.throttle_max =
                        (throttleA > throttleB) ? throttleA : throttleB;

                    const bool steeringOk =
                        candidate.steering_min < candidate.steering_center &&
                        candidate.steering_center < candidate.steering_max;

                    const bool throttleOk =
                        candidate.throttle_min < candidate.throttle_center &&
                        candidate.throttle_center < candidate.throttle_max;

                    if (steeringOk && throttleOk) {
                        const int8_t steeringSlot = RadioInputMap_findFunction(
                            workingRadioControls,
                            RADIO_INPUT_STEERING
                        );
                        const int8_t throttleSlot = RadioInputMap_findFunction(
                            workingRadioControls,
                            RADIO_INPUT_THROTTLE
                        );
                        if (steeringSlot < 0 || throttleSlot < 0) {
                            resetCalibrationCaptures(true);
                            break;
                        }
                        RadioInputSlotSettings &steering =
                            workingRadioControls.inputs[steeringSlot];
                        RadioInputSlotSettings &throttle =
                            workingRadioControls.inputs[throttleSlot];
                        steering.minimum = candidate.steering_min;
                        steering.center = candidate.steering_center;
                        steering.maximum = candidate.steering_max;
                        steering.calibratedInverted = steeringA > steeringB;
                        throttle.minimum = candidate.throttle_min;
                        throttle.center = candidate.throttle_center;
                        throttle.maximum = candidate.throttle_max;
                        // The wizard captures physical REVERSE first and
                        // FORWARD last. Remember their raw ADC relationship
                        // so curves and all later processing use physical
                        // direction rather than potentiometer wiring order.
                        throttle.calibratedInverted = throttleA > throttleB;
                        ModelManager_saveRadioControlSettings(
                            workingRadioControls
                        );

                        calibrationSaved = candidate;
                        calibrationJustFinished = true;

                        DEBUG_PRINTLN("[MENU] Calibration saved");

                        setScreen(SCREEN_SETTINGS_BASIC);
                    } else {
                        DEBUG_PRINTLN(
                            "[MENU] Calibration rejected: center must be "
                            "between both captured extremes"
                        );

                        resetCalibrationCaptures(true);
                    }
                    break;
                }

                default:
                    break;
            }

            redraw();
        }

        return;
    }
}

void BasicSettingsEditor_handleTouch(
    UiScreen currentScreen,
    int actionOrFieldIndex
) {
    if (InputMapEditor_ownsScreen(currentScreen)) {
        InputMapEditor_handleTouch(currentScreen, actionOrFieldIndex);
        return;
    }
    if (currentScreen == SCREEN_BASIC_CHANNEL_PICK) {
        if (
            pendingBasicEdit == BASIC_EDIT_REVERSE &&
            actionOrFieldIndex == UI_GLOBAL_ACTION_SAVE
        ) {
            saveInlineReverseList();
            return;
        }
        if (
            actionOrFieldIndex >= 0 &&
            actionOrFieldIndex < CRSF_CHANNEL_COUNT
        ) {
            editingChannel = actionOrFieldIndex;
            if (pendingBasicEdit == BASIC_EDIT_REVERSE) {
                workingModel.channels[editingChannel].reversed =
                    !workingModel.channels[editingChannel].reversed;
                workingModelDirty = true;
                redraw();
            } else {
                openPendingEditor();
            }
        }
        return;
    }

    if (actionOrFieldIndex == UI_GLOBAL_ACTION_SAVE) {
        BasicSettingsEditor_handleInput(
            currentScreen,
            false,
            false,
            false,
            false,
            true
        );
        return;
    }

    if (currentScreen == SCREEN_BASIC_EDIT_EXPO) {
        if (
            actionOrFieldIndex >= 0 &&
            actionOrFieldIndex < CRSF_CHANNEL_COUNT
        ) {
            editingChannel = actionOrFieldIndex;
            drExpoPhysicalTarget = 0;
        } else if (actionOrFieldIndex == UI_DR_EXPO_ACTION_RATE) {
            editingDrRate = true;
            drExpoPhysicalTarget = 1;
        } else if (actionOrFieldIndex == UI_DR_EXPO_ACTION_EXPO) {
            editingDrRate = false;
            drExpoPhysicalTarget = 2;
        } else if (actionOrFieldIndex == UI_VALUE_ACTION_DECREMENT) {
            adjustDrExpoValue(-1);
        } else if (actionOrFieldIndex == UI_VALUE_ACTION_INCREMENT) {
            adjustDrExpoValue(1);
        } else {
            return;
        }
        redraw();
        return;
    }

    if (
        (currentScreen == SCREEN_BASIC_EDIT_ENDPOINTS ||
         currentScreen == SCREEN_BASIC_EDIT_TRIM) &&
        actionOrFieldIndex >= UI_CHANNEL_EDITOR_ACTION_CHANNEL_BASE &&
        actionOrFieldIndex <
            UI_CHANNEL_EDITOR_ACTION_CHANNEL_BASE + CRSF_CHANNEL_COUNT
    ) {
        editingChannel =
            actionOrFieldIndex - UI_CHANNEL_EDITOR_ACTION_CHANNEL_BASE;
        channelEditorChannelFocused = true;
        redraw();
        return;
    }

    if (currentScreen == SCREEN_BASIC_CALIBRATION) {
        if (actionOrFieldIndex == UI_VALUE_ACTION_DECREMENT) {
            BasicSettingsEditor_handleBack(currentScreen);
        } else if (actionOrFieldIndex == UI_VALUE_ACTION_SAVE) {
            BasicSettingsEditor_handleInput(
                currentScreen,
                false,
                false,
                false,
                false,
                true
            );
        }
        return;
    }

    if (actionOrFieldIndex == UI_VALUE_ACTION_DECREMENT) {
        if (
            currentScreen == SCREEN_BASIC_EDIT_ENDPOINTS ||
            currentScreen == SCREEN_BASIC_EDIT_TRIM
        ) channelEditorChannelFocused = false;
        BasicSettingsEditor_handleInput(
            currentScreen,
            false,
            true,
            false,
            false,
            false
        );
        return;
    }

    if (actionOrFieldIndex == UI_VALUE_ACTION_INCREMENT) {
        if (
            currentScreen == SCREEN_BASIC_EDIT_ENDPOINTS ||
            currentScreen == SCREEN_BASIC_EDIT_TRIM
        ) channelEditorChannelFocused = false;
        BasicSettingsEditor_handleInput(
            currentScreen,
            true,
            false,
            false,
            false,
            false
        );
        return;
    }

    if (actionOrFieldIndex == UI_VALUE_ACTION_SAVE) {
        BasicSettingsEditor_handleInput(
            currentScreen,
            false,
            false,
            false,
            false,
            true
        );
        return;
    }

    if (
        currentScreen == SCREEN_BASIC_EDIT_ENDPOINTS &&
        actionOrFieldIndex >= 0 &&
        actionOrFieldIndex < 3
    ) {
        endpointSubField = actionOrFieldIndex;
        channelEditorChannelFocused = false;
        redraw();
    } else if (
        currentScreen == SCREEN_BASIC_DEAD_ZONE &&
        actionOrFieldIndex >= 0 &&
        actionOrFieldIndex < 2
    ) {
        deadZoneSubField = actionOrFieldIndex;
        redraw();
    }
}

void BasicSettingsEditor_handleFocus(UiScreen currentScreen, int fieldIndex) {
    if (InputMapEditor_ownsScreen(currentScreen)) {
        InputMapEditor_handleFocus(currentScreen, fieldIndex);
        return;
    }
    if (
        (currentScreen == SCREEN_BASIC_EDIT_ENDPOINTS ||
         currentScreen == SCREEN_BASIC_EDIT_TRIM) &&
        fieldIndex >= UI_CHANNEL_EDITOR_ACTION_CHANNEL_BASE &&
        fieldIndex <
            UI_CHANNEL_EDITOR_ACTION_CHANNEL_BASE + CRSF_CHANNEL_COUNT
    ) {
        editingChannel = fieldIndex - UI_CHANNEL_EDITOR_ACTION_CHANNEL_BASE;
        channelEditorChannelFocused = true;
    } else if (
        currentScreen == SCREEN_BASIC_CHANNEL_PICK &&
        fieldIndex >= 0 && fieldIndex < CRSF_CHANNEL_COUNT
    ) {
        editingChannel = fieldIndex;
    } else if (
        currentScreen == SCREEN_BASIC_EDIT_ENDPOINTS &&
        fieldIndex >= 0 && fieldIndex < 3
    ) {
        endpointSubField = fieldIndex;
        channelEditorChannelFocused = false;
    } else if (
        currentScreen == SCREEN_BASIC_EDIT_TRIM &&
        fieldIndex == 0
    ) {
        channelEditorChannelFocused = false;
    } else if (
        currentScreen == SCREEN_BASIC_DEAD_ZONE &&
        fieldIndex >= 0 && fieldIndex < 2
    ) {
        deadZoneSubField = fieldIndex;
    }
}

// Lets MenuManager.cpp know the calibration wizard just completed
// and returned to SCREEN_SETTINGS_BASIC, so it can keep the
// Calibration item selected. Consumed once per completion.
bool BasicSettingsEditor_wasCalibrationJustFinished() {
    bool result = calibrationJustFinished;
    calibrationJustFinished = false;
    return result;
}

// ==========================================================
// BACK NAVIGATION
// ==========================================================

BasicSettingsEditor_BackResult BasicSettingsEditor_handleBack(UiScreen currentScreen) {
    if (InputMapEditor_ownsScreen(currentScreen)) {
        if (InputMapEditor_handleBack(currentScreen)) {
            setScreen(SCREEN_SETTINGS_BASIC);
            redraw();
            return BASIC_SETTINGS_BACK_TO_BASIC_LIST;
        }
        return BASIC_SETTINGS_BACK_STAYED_IN_EDITOR;
    }
    if (currentScreen == SCREEN_BASIC_EDIT_EXPO) {
        commitWorkingModel();
        pendingBasicEdit = BASIC_EDIT_NONE;
        drExpoPhysicalTarget = 0;
        setScreen(SCREEN_SETTINGS_BASIC);
        redraw();
        return BASIC_SETTINGS_BACK_TO_BASIC_LIST;
    }
    // Reverse retains its compact overview. The combined channel editors save
    // on exit and return directly to Basic Settings.
    if (
        currentScreen == SCREEN_BASIC_EDIT_ENDPOINTS ||
        currentScreen == SCREEN_BASIC_EDIT_TRIM
    ) {
        commitWorkingModel();
        pendingBasicEdit = BASIC_EDIT_NONE;
        endpointSubField = 0;
        channelEditorChannelFocused = true;
        setScreen(SCREEN_SETTINGS_BASIC);
        redraw();
        return BASIC_SETTINGS_BACK_TO_BASIC_LIST;
    }

    if (
        currentScreen == SCREEN_BASIC_EDIT_REVERSE ||
        currentScreen == SCREEN_BASIC_EDIT_RATE ||
        currentScreen == SCREEN_BASIC_EDIT_CHANNEL_MAP
    ) {
        endpointSubField = 0;
        setScreen(SCREEN_BASIC_CHANNEL_PICK);
        redraw();
        return BASIC_SETTINGS_BACK_STAYED_IN_EDITOR;
    }

    // Leaving the complete channel-setting flow is its single commit point.
    if (currentScreen == SCREEN_BASIC_CHANNEL_PICK) {
        if (workingModelLoaded) commitWorkingModel();
        pendingBasicEdit = BASIC_EDIT_NONE;
        setScreen(SCREEN_SETTINGS_BASIC);
        redraw();
        return BASIC_SETTINGS_BACK_TO_BASIC_LIST;
    }

    if (
        currentScreen == SCREEN_BASIC_DEAD_ZONE
    ) {
        if (workingRadioControlsDirty) {
            ModelManager_saveRadioControlSettings(workingRadioControls);
            workingRadioControlsDirty = false;
        }
        deadZoneSubField = 0;
        setScreen(SCREEN_SETTINGS_BASIC);
        redraw();
        return BASIC_SETTINGS_BACK_TO_BASIC_LIST;
    }

    // Calibration is its own flow, not nested under channel pick,
    // so LEFT returns straight to Basic Settings.
    if (currentScreen == SCREEN_BASIC_CALIBRATION) {
        resetCalibrationCaptures(false);
        setScreen(SCREEN_SETTINGS_BASIC);
        redraw();
        return BASIC_SETTINGS_BACK_TO_BASIC_LIST;
    }

    // Not one of ours -- shouldn't be reached if the caller already
    // checked BasicSettingsEditor_ownsScreen() first.
    return BASIC_SETTINGS_BACK_TO_BASIC_LIST;
}
