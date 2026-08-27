#include "ModelTimerEditor.h"

#include "ModelManager.h"
#include "BatterySafety.h"
#include "ModelTimer.h"
#include "ModelTimerSettingsView.h"
#include "SharedState.h"
#include "UiGlobalActions.h"
#include "UiTabbedMenuView.h"
#include "UiManager.h"
#include "TransmitterMenuIds.h"

namespace {

constexpr int ROW_COUNT = 5;

ModelTimerEditor_NavigateFn navigateFn = nullptr;
ModelTimerEditor_RedrawFn redrawFn = nullptr;
uint8_t activeModelIndex = 1;
ModelConfig workingModel;
TransmitterSettings workingTransmitter;
uint8_t selectedTimer = 0;
int selectedRow = 0;
bool dirty = false;
bool transmitterDirty = false;

void navigate(UiScreen screen) {
    if (navigateFn != nullptr) navigateFn(screen);
}

void redraw() {
    if (redrawFn != nullptr) redrawFn();
}

ModelTimerConfig &timerConfig() {
    return selectedTimer == 0 ? workingModel.timer : workingModel.timer2;
}

void loadWorking() {
    uint8_t index = activeModelIndex;
    if (!SharedState_getActiveModel(workingModel, index, 0)) {
        workingModel = ModelManager_createDefaultModel(activeModelIndex);
    }
    dirty = false;
    workingTransmitter = BatterySafety_settings();
    transmitterDirty = false;
}

void publishTimers(bool resetSessions) {
    ModelTimer_configure(
        workingModel.timer,
        workingModel.timer2,
        workingModel.timerButtonStartChannel[0],
        workingModel.timerButtonStartChannel[1],
        resetSessions
    );
}

void save() {
    bool saved = true;
    if (dirty) {
        if (ModelManager_commitActiveModel(
                activeModelIndex,
                workingModel,
                ACTIVE_MODEL_COMMIT_LIVE_TUNING
            )) {
            publishTimers(true);
            dirty = false;
        } else saved = false;
    }
    if (transmitterDirty) {
        if (ModelManager_saveTransmitterSettings(workingTransmitter)) {
            BatterySafety_configure(workingTransmitter);
            transmitterDirty = false;
        } else saved = false;
    }
    if (!saved) {
        UiManager_showRuntimeToast("SAVE FAILED", "TIMER SETTINGS REMAIN UNSAVED");
        return;
    }
    navigate(SCREEN_SETTINGS_TRANSMITTER);
}

void markChanged() {
    timerConfig().throttleAutoStart =
        workingModel.timerButtonStartChannel[selectedTimer] >= 0;
    dirty = true;
    if (ModelManager_previewActiveModel(activeModelIndex, workingModel)) {
        publishTimers(false);
    }
    redraw();
}

void selectTimer(uint8_t timerIndex) {
    if (timerIndex >= MODEL_TIMER_COUNT || timerIndex == selectedTimer) return;
    selectedTimer = timerIndex;
    redraw();
}

void activateRow(int row) {
    if (row < 0 || row >= ROW_COUNT) return;
    selectedRow = row;
    if (row <= 3) {
        ModelTimerSettingsView_openInlineDropdown(row);
    } else {
        ModelTimer_reset(selectedTimer);
        redraw();
    }
}

void cyclePhysicalValue() {
    ModelTimerConfig &timer = timerConfig();
    if (selectedRow == 0) {
        timer.mode = timer.mode == MODEL_TIMER_COUNT_UP
            ? MODEL_TIMER_COUNT_DOWN
            : MODEL_TIMER_COUNT_UP;
    } else if (selectedRow == 1) {
        timer.durationSeconds = timer.durationSeconds >= 3600
            ? 60
            : timer.durationSeconds + 60;
    } else if (selectedRow == 2) {
        int channel = workingModel.timerButtonStartChannel[selectedTimer] + 1;
        if (channel >= CRSF_CHANNEL_COUNT) channel = -1;
        workingModel.timerButtonStartChannel[selectedTimer] = channel;
    } else if (selectedRow == 3) {
        workingTransmitter.timerAlarmEnabled =
            !workingTransmitter.timerAlarmEnabled;
        transmitterDirty = true;
        BatterySafety_configure(workingTransmitter);
        redraw();
        return;
    } else {
        ModelTimer_reset(selectedTimer);
        redraw();
        return;
    }
    markChanged();
}

}  // namespace

void ModelTimerEditor_begin(
    uint8_t modelIndex,
    ModelTimerEditor_NavigateFn navigateCallback,
    ModelTimerEditor_RedrawFn redrawCallback
) {
    activeModelIndex = modelIndex;
    navigateFn = navigateCallback;
    redrawFn = redrawCallback;
}

void ModelTimerEditor_setActiveModelIndex(uint8_t index) {
    activeModelIndex = index;
}

bool ModelTimerEditor_openFromTransmitterList(int itemIndex) {
    if (itemIndex != TX_MENU_TIMER) return false;
    loadWorking();
    selectedTimer = 0;
    selectedRow = 0;
    navigate(SCREEN_MODEL_TIMER_SETTINGS);
    return true;
}

bool ModelTimerEditor_ownsScreen(UiScreen screen) {
    return screen == SCREEN_MODEL_TIMER_SETTINGS;
}

void ModelTimerEditor_render(UiScreen screen) {
    if (screen == SCREEN_MODEL_TIMER_SETTINGS) {
        ModelTimerSettingsView_show(
            workingModel,
            workingTransmitter.timerAlarmEnabled,
            selectedTimer,
            selectedRow
        );
    }
}

void ModelTimerEditor_handleBack(UiScreen) {
    save();
}

void ModelTimerEditor_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
) {
    if (screen != SCREEN_MODEL_TIMER_SETTINGS) return;
    if (left) {
        save();
        return;
    }
    if (right) {
        selectTimer((selectedTimer + 1) % MODEL_TIMER_COUNT);
        return;
    }
    if (up) selectedRow = selectedRow <= 0 ? ROW_COUNT - 1 : selectedRow - 1;
    else if (down) selectedRow = selectedRow >= ROW_COUNT - 1 ? 0 : selectedRow + 1;
    if (up || down) redraw();
    else if (mid) cyclePhysicalValue();
}

void ModelTimerEditor_handleTouch(UiScreen screen, int itemOrAction) {
    if (screen != SCREEN_MODEL_TIMER_SETTINGS) return;
    if (itemOrAction == UI_GLOBAL_ACTION_SAVE) {
        save();
        return;
    }
    if (itemOrAction >= UI_TABBED_MENU_ACTION_TAB_BASE &&
        itemOrAction < UI_TABBED_MENU_ACTION_TAB_BASE + MODEL_TIMER_COUNT) {
        selectTimer((uint8_t)(
            itemOrAction - UI_TABBED_MENU_ACTION_TAB_BASE));
        return;
    }
    if (itemOrAction >= UI_TIMER_DROPDOWN_MODE_BASE &&
        itemOrAction < UI_TIMER_DROPDOWN_MODE_BASE + 2) {
        timerConfig().mode = (ModelTimerMode)(
            itemOrAction - UI_TIMER_DROPDOWN_MODE_BASE);
        markChanged();
        return;
    }
    if (itemOrAction >= UI_TIMER_DROPDOWN_DURATION_BASE &&
        itemOrAction < UI_TIMER_DROPDOWN_DURATION_BASE + 60) {
        timerConfig().durationSeconds = (uint16_t)(
            itemOrAction - UI_TIMER_DROPDOWN_DURATION_BASE + 1) * 60;
        markChanged();
        return;
    }
    if (itemOrAction >= UI_TIMER_DROPDOWN_START_BASE &&
        itemOrAction <= UI_TIMER_DROPDOWN_START_BASE + CRSF_CHANNEL_COUNT) {
        workingModel.timerButtonStartChannel[selectedTimer] = (int8_t)(
            itemOrAction - UI_TIMER_DROPDOWN_START_BASE - 1);
        markChanged();
        return;
    }
    if (itemOrAction >= UI_TIMER_DROPDOWN_ALERT_BASE &&
        itemOrAction < UI_TIMER_DROPDOWN_ALERT_BASE + 2) {
        workingTransmitter.timerAlarmEnabled =
            itemOrAction - UI_TIMER_DROPDOWN_ALERT_BASE == 1;
        transmitterDirty = true;
        BatterySafety_configure(workingTransmitter);
        redraw();
        return;
    }
    if (itemOrAction >= 0 && itemOrAction < ROW_COUNT) {
        activateRow(itemOrAction);
    }
}

void ModelTimerEditor_handleFocus(UiScreen screen, int itemIndex) {
    if (screen == SCREEN_MODEL_TIMER_SETTINGS &&
        itemIndex >= 0 && itemIndex < ROW_COUNT) {
        selectedRow = itemIndex;
    }
}
