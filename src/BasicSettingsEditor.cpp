#include "BasicSettingsEditor.h"
#include "BasicSettingsView.h"

#include "ChannelValueUtils.h"
#include "Debug.h"
#include "InputMapEditor.h"
#include "RadioInputMap.h"
#include "UiGlobalActions.h"
#include "UiExpoEditorView.h"
#include "UiChannelEditorView.h"
#include "UiManager.h"
#include "ModelManager.h"
#include "SharedState.h"

static BasicSettingsEditor_SetScreenFn setScreen = nullptr;
static BasicSettingsEditor_RedrawFn redraw = nullptr;

// Editors share one working copy and commit on exit.
static BasicEditKind pendingBasicEdit = BASIC_EDIT_NONE;

static int editingChannel = 0;

// Physical side selected in the endpoint editor.
static int endpointSubField = 0; // 0=left/brake/- side, 1=right/forward/+ side
static bool channelEditorChannelFocused = true;
static int deadZoneSubField = 0; // 0=steering, 1=throttle
static RadioControlSettings workingRadioControls;
static bool workingRadioControlsDirty = false;
static int drExpoPhysicalTarget = 0; // 0=channel, 1=side, 2=DR, 3=Expo
static bool editingDrRate = true;
static bool editingPositiveSide = true;
static bool editingDigitalTrim = true;
static int trimSubField = 0;

static bool endpointFieldUsesUpperLimit(
    const ChannelConfig &config,
    int field
) {
    const bool positivePhysicalSide = field == 1;
    // UI labels follow physical direction after reversal.
    return positivePhysicalSide != config.reversed;
}

static bool adjustEndpointPercent(
    ChannelConfig &config,
    int field,
    int direction
) {
    const bool upperLimit = endpointFieldUsesUpperLimit(config, field);
    const int current =
        ChannelValueUtils_endpointPercent(config, upperLimit);
    const int target = constrain(current + direction, 1, 100);
    if (target == current) return false;

    const int span = upperLimit
        ? CRSF_CHANNEL_MAX - (int)config.midOut
        : (int)config.midOut - CRSF_CHANNEL_MIN;
    const int travel = (span * target + 50) / 100;
    if (upperLimit) {
        config.maxOut = (uint16_t)((int)config.midOut + travel);
    } else {
        config.minOut = (uint16_t)((int)config.midOut - travel);
    }
    return true;
}

// Live preview working copy; persisted on exit.
static ModelConfig workingModel;
static bool workingModelLoaded = false;
static bool workingModelDirty = false;
static bool workingModelSafetyDirty = false;

static uint8_t activeModelIndexForEdits = 1;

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
    editingPositiveSide = true;
    editingDigitalTrim = true;
    trimSubField = 0;
    workingModelLoaded = false;
    workingModelDirty = false;
    workingModelSafetyDirty = false;
    workingRadioControlsDirty = false;
    workingRadioControls = ModelManager_getRadioControlSettings();
    InputMapEditor_begin(setScreenFn, redrawFn);

    DEBUG_PRINTLN("[SYSTEM] BasicSettingsEditor ready");
}

void BasicSettingsEditor_setActiveModelIndex(uint8_t index) {
    activeModelIndexForEdits = index;
    workingModelLoaded = false;
    workingModelDirty = false;
    workingModelSafetyDirty = false;
}

bool BasicSettingsEditor_ownsScreen(UiScreen screen) {
    if (InputMapEditor_ownsScreen(screen)) return true;
    switch (screen) {
        case SCREEN_BASIC_CHANNEL_PICK:
        case SCREEN_BASIC_EDIT_ENDPOINTS:
        case SCREEN_BASIC_EDIT_TRIM:
        case SCREEN_BASIC_EDIT_EXPO:
        case SCREEN_BASIC_DEAD_ZONE:
            return true;
        default:
            return false;
    }
}

static void loadWorkingModelIfNeeded() {
    if (workingModelLoaded) return;

    uint8_t idx;
    if (SharedState_getActiveModel(workingModel, idx)) {
        workingModelLoaded = true;
    } else {
        // Shared state may be unavailable during startup recovery.
        workingModel = ModelManager_createDefaultModel(activeModelIndexForEdits);
        workingModelLoaded = true;
    }
    workingModelDirty = false;
    workingModelSafetyDirty = false;
}

static bool commitWorkingModel() {
    if (workingModelDirty) {
        const ActiveModelCommitPolicy policy = workingModelSafetyDirty
            ? ACTIVE_MODEL_COMMIT_REQUIRE_PREFLIGHT
            : ACTIVE_MODEL_COMMIT_LIVE_TUNING;
        if (!ModelManager_commitActiveModel(
                activeModelIndexForEdits,
                workingModel,
                policy
            )) {
            UiManager_showRuntimeToast("SAVE FAILED", "MODEL COMMIT ERROR");
            return false;
        }
    }
    workingModelLoaded = false;
    workingModelDirty = false;
    workingModelSafetyDirty = false;
    return true;
}

static bool commitWorkingRadioControls() {
    if (!workingRadioControlsDirty) return true;
    if (!ModelManager_saveRadioControlSettings(workingRadioControls)) {
        UiManager_showRuntimeToast("SAVE FAILED", "INPUT STORAGE ERROR");
        return false;
    }
    workingRadioControlsDirty = false;
    return true;
}

// Publish tuning previews without writing NVS.
static void publishWorkingModel() {
    if (!workingModelLoaded) return;
    if (!ModelManager_previewActiveModel(
            activeModelIndexForEdits,
            workingModel
        )) {
        DEBUG_PRINTLN("[UI] Live model preview publish failed");
    }
}

static void publishWorkingRadioControls() {
    if (!ModelManager_previewRadioControlSettings(workingRadioControls)) {
        DEBUG_PRINTLN("[UI] Live radio-control preview publish failed");
    }
}

static bool setDeadZoneValue(int field, int value) {
    const RadioInputFunction role = field == 0
        ? RADIO_INPUT_STEERING
        : RADIO_INPUT_THROTTLE;
    const int8_t slot = RadioInputMap_findFunction(
        workingRadioControls, role);
    if (slot < 0) return false;
    uint8_t &target = workingRadioControls.inputs[slot].deadZonePercent;
    const uint8_t constrained = (uint8_t)constrain(value, 0, 20);
    if (target == constrained) return false;
    target = constrained;
    workingRadioControlsDirty = true;
    publishWorkingRadioControls();
    return true;
}

static void showChannelPick() {
    loadWorkingModelIfNeeded();
    const RadioControlSettings inputs =
        ModelManager_getRadioControlSettings();
    BasicSettingsView_showChannelPick(
        pendingBasicEdit,
        workingModel,
        inputs,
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
        workingModel,
        editingChannel,
        channelEditorChannelFocused,
        editingDigitalTrim,
        trimSubField
    );
}

static void showEditExpo() {
    BasicSettingsView_showDrExpo(
        workingModel,
        editingChannel,
        editingDrRate,
        editingPositiveSide
    );
}

static void showDeadZoneEditor() {
    BasicSettingsView_showDeadZone(workingRadioControls, deadZoneSubField);
}

void BasicSettingsEditor_render(UiScreen currentScreen) {
    if (InputMapEditor_ownsScreen(currentScreen)) {
        InputMapEditor_render(currentScreen);
        return;
    }
    switch (currentScreen) {
        case SCREEN_BASIC_CHANNEL_PICK:   showChannelPick();     break;
        case SCREEN_BASIC_EDIT_ENDPOINTS: showEditEndpoints();   break;
        case SCREEN_BASIC_EDIT_TRIM:      showEditTrim();        break;
        case SCREEN_BASIC_EDIT_EXPO:      showEditExpo();        break;
        case SCREEN_BASIC_DEAD_ZONE:      showDeadZoneEditor(); break;
        default: break;
    }
}

void BasicSettingsEditor_refreshInputCalibrationLive(UiScreen currentScreen) {
    InputMapEditor_refreshCalibrationLive(currentScreen);
}

void BasicSettingsEditor_refreshChannelOutputLive(UiScreen currentScreen) {
    if (
        currentScreen != SCREEN_BASIC_EDIT_ENDPOINTS &&
        currentScreen != SCREEN_BASIC_EDIT_TRIM
    ) return;
    BasicSettingsView_refreshChannelLive(editingChannel);
}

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

    if (selectedIndex == 3) {
        pendingBasicEdit = BASIC_EDIT_EXPO;
        editingChannel = 0;
        editingDrRate = true;
        editingPositiveSide = true;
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
        // Ignore a stale menu index.
        return;
    }

    pendingBasicEdit = kindForIndex[selectedIndex];
    editingChannel = 0;
    endpointSubField = 0;
    trimSubField = 0;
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

static void saveInlineReverseList() {
    if (!commitWorkingModel()) return;
    pendingBasicEdit = BASIC_EDIT_NONE;
    setScreen(SCREEN_SETTINGS_BASIC);
    redraw();
}

static void openPendingEditor() {
    switch (pendingBasicEdit) {
        case BASIC_EDIT_REVERSE:     setScreen(SCREEN_BASIC_CHANNEL_PICK); break;
        case BASIC_EDIT_ENDPOINTS:   setScreen(SCREEN_BASIC_EDIT_ENDPOINTS); break;
        case BASIC_EDIT_TRIM:        setScreen(SCREEN_BASIC_EDIT_TRIM); break;
        case BASIC_EDIT_EXPO:        setScreen(SCREEN_BASIC_EDIT_EXPO); break;
        default:
            setScreen(SCREEN_SETTINGS_BASIC);
            break;
    }
    endpointSubField = 0;
    redraw();
}

static void adjustDrExpoValue(int direction) {
    DirectionalChannelResponse &response =
        workingModel.response[editingChannel];
    if (editingDrRate) {
        uint8_t &rate = editingPositiveSide
            ? response.positiveRatePercent
            : response.negativeRatePercent;
        rate = (uint8_t)constrain(
            (int)rate + direction,
            0,
            100
        );
    } else {
        int8_t &expo = editingPositiveSide
            ? response.positiveExpoPercent
            : response.negativeExpoPercent;
        expo = (int8_t)constrain(
            (int)expo + direction,
            -100,
            100
        );
    }
    workingModelDirty = true;
    publishWorkingModel();
}

static void saveDrExpo() {
    if (!commitWorkingModel()) return;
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
                workingModelSafetyDirty = true;
                redraw();
            } else if (right) {
                saveInlineReverseList();
            }
        } else if (mid || right) {
            openPendingEditor();
        }

        return;
    }

    if (currentScreen == SCREEN_BASIC_EDIT_ENDPOINTS) {
        ChannelConfig &cfg = workingModel.channels[editingChannel];

        if (right) {
            if (channelEditorChannelFocused) {
                channelEditorChannelFocused = false;
                endpointSubField = 0;
            } else if (endpointSubField < 1) {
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
            if (!adjustEndpointPercent(
                    cfg,
                    endpointSubField,
                    up ? 1 : -1
                )) return;
            workingModelDirty = true;
            publishWorkingModel();
            redraw();
            return;
        }

        if (mid) {
            if (!commitWorkingModel()) return;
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
            if (editingDigitalTrim && trimSubField == 1) {
                uint8_t &step =
                    workingModel.digitalTrimStepPercent[editingChannel];
                step = (uint8_t)constrain(
                    (int)step + (up ? 1 : -1), 1, 20);
            } else {
                int8_t &trim = editingDigitalTrim
                    ? workingModel.digitalTrimPercent[editingChannel]
                    : cfg.trim;
                const int step = editingDigitalTrim
                    ? workingModel.digitalTrimStepPercent[editingChannel]
                    : 1;
                trim = (int8_t)constrain(
                    (int)trim + (up ? step : -step), -100, 100);
            }
            workingModelDirty = true;
            publishWorkingModel();
            redraw();
        }

        if (mid) {
            if (!commitWorkingModel()) return;
            pendingBasicEdit = BASIC_EDIT_NONE;
            channelEditorChannelFocused = true;
            setScreen(SCREEN_SETTINGS_BASIC);
            redraw();
        }

        return;
    }

    if (currentScreen == SCREEN_BASIC_EDIT_EXPO) {
        if (right) {
            drExpoPhysicalTarget = (drExpoPhysicalTarget + 1) % 4;
            if (drExpoPhysicalTarget == 2) editingDrRate = true;
            else if (drExpoPhysicalTarget == 3) editingDrRate = false;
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
                workingRadioControls, role);
            if (slot >= 0 && setDeadZoneValue(
                    deadZoneSubField,
                    (int)workingRadioControls.inputs[slot].deadZonePercent +
                        (up ? 1 : -1))) {
                redraw();
            }
            return;
        }

        if (mid) {
            if (!commitWorkingRadioControls()) return;
            setScreen(SCREEN_SETTINGS_BASIC);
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
    if (currentScreen == SCREEN_BASIC_DEAD_ZONE) {
        int field = -1;
        int value = 0;
        if (actionOrFieldIndex >= UI_DEAD_ZONE_STEERING_BASE &&
            actionOrFieldIndex <= UI_DEAD_ZONE_STEERING_BASE + 20) {
            field = 0;
            value = actionOrFieldIndex - UI_DEAD_ZONE_STEERING_BASE;
        } else if (actionOrFieldIndex >= UI_DEAD_ZONE_THROTTLE_BASE &&
            actionOrFieldIndex <= UI_DEAD_ZONE_THROTTLE_BASE + 20) {
            field = 1;
            value = actionOrFieldIndex - UI_DEAD_ZONE_THROTTLE_BASE;
        }
        if (field >= 0) {
            deadZoneSubField = field;
            if (setDeadZoneValue(field, value)) {
                char label[28];
                snprintf(label, sizeof(label), "%s %d%%",
                    field == 0 ? "STEERING" : "THROTTLE", value);
                UiManager_updateMenuItemText(field, label);
            }
            return;
        }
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
                workingModelSafetyDirty = true;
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
            drExpoPhysicalTarget = 2;
        } else if (actionOrFieldIndex == UI_DR_EXPO_ACTION_EXPO) {
            editingDrRate = false;
            drExpoPhysicalTarget = 3;
        } else if (actionOrFieldIndex == UI_DR_EXPO_ACTION_NEGATIVE) {
            editingPositiveSide = false;
            drExpoPhysicalTarget = 1;
        } else if (actionOrFieldIndex == UI_DR_EXPO_ACTION_POSITIVE) {
            editingPositiveSide = true;
            drExpoPhysicalTarget = 1;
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
        currentScreen == SCREEN_BASIC_EDIT_TRIM &&
        actionOrFieldIndex >= UI_CHANNEL_EDITOR_ACTION_TAB_BASE &&
        actionOrFieldIndex < UI_CHANNEL_EDITOR_ACTION_TAB_BASE + 2
    ) {
        editingDigitalTrim =
            actionOrFieldIndex == UI_CHANNEL_EDITOR_ACTION_TAB_BASE;
        trimSubField = 0;
        channelEditorChannelFocused = false;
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
        actionOrFieldIndex < 2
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
        fieldIndex >= 0 && fieldIndex < 2
    ) {
        endpointSubField = fieldIndex;
        channelEditorChannelFocused = false;
    } else if (
        currentScreen == SCREEN_BASIC_EDIT_TRIM &&
        fieldIndex >= 0 && fieldIndex < (editingDigitalTrim ? 2 : 1)
    ) {
        trimSubField = fieldIndex;
        channelEditorChannelFocused = false;
    } else if (
        currentScreen == SCREEN_BASIC_DEAD_ZONE &&
        fieldIndex >= 0 && fieldIndex < 2
    ) {
        deadZoneSubField = fieldIndex;
    }
}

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
        if (!commitWorkingModel()) {
            return BASIC_SETTINGS_BACK_STAYED_IN_EDITOR;
        }
        pendingBasicEdit = BASIC_EDIT_NONE;
        drExpoPhysicalTarget = 0;
        setScreen(SCREEN_SETTINGS_BASIC);
        redraw();
        return BASIC_SETTINGS_BACK_TO_BASIC_LIST;
    }
    if (
        currentScreen == SCREEN_BASIC_EDIT_ENDPOINTS ||
        currentScreen == SCREEN_BASIC_EDIT_TRIM
    ) {
        if (!commitWorkingModel()) {
            return BASIC_SETTINGS_BACK_STAYED_IN_EDITOR;
        }
        pendingBasicEdit = BASIC_EDIT_NONE;
        endpointSubField = 0;
        channelEditorChannelFocused = true;
        setScreen(SCREEN_SETTINGS_BASIC);
        redraw();
        return BASIC_SETTINGS_BACK_TO_BASIC_LIST;
    }

    if (currentScreen == SCREEN_BASIC_CHANNEL_PICK) {
        if (workingModelLoaded && !commitWorkingModel()) {
            return BASIC_SETTINGS_BACK_STAYED_IN_EDITOR;
        }
        pendingBasicEdit = BASIC_EDIT_NONE;
        setScreen(SCREEN_SETTINGS_BASIC);
        redraw();
        return BASIC_SETTINGS_BACK_TO_BASIC_LIST;
    }

    if (
        currentScreen == SCREEN_BASIC_DEAD_ZONE
    ) {
        if (!commitWorkingRadioControls()) {
            return BASIC_SETTINGS_BACK_STAYED_IN_EDITOR;
        }
        deadZoneSubField = 0;
        setScreen(SCREEN_SETTINGS_BASIC);
        redraw();
        return BASIC_SETTINGS_BACK_TO_BASIC_LIST;
    }

    return BASIC_SETTINGS_BACK_TO_BASIC_LIST;
}
