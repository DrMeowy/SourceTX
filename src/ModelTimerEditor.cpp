#include "ModelTimerEditor.h"

#include "ModelManager.h"
#include "ModelTimer.h"
#include "ModelTimerSettingsView.h"
#include "SharedState.h"
#include "UiGlobalActions.h"
#include "UiManager.h"
#include "UiValueEditorView.h"

namespace {

constexpr int ROWS_PER_TIMER = 4;
constexpr int ROW_COUNT = ROWS_PER_TIMER * MODEL_TIMER_COUNT;

ModelTimerEditor_NavigateFn navigateFn = nullptr;
ModelTimerEditor_RedrawFn redrawFn = nullptr;
uint8_t activeModelIndex = 1;
ModelConfig workingModel;
int selected = 0;
ModelTimerValueKind valueKind = MODEL_TIMER_VALUE_NONE;
uint8_t valueTimerIndex = 0;
bool dirty = false;

void navigate(UiScreen screen) {
    if (navigateFn != nullptr) navigateFn(screen);
}

void redraw() {
    if (redrawFn != nullptr) redrawFn();
}

ModelTimerConfig &timerConfig(uint8_t index) {
    return index == 0 ? workingModel.timer : workingModel.timer2;
}

void loadWorking() {
    uint8_t index = activeModelIndex;
    if (!SharedState_getActiveModel(workingModel, index, 0)) {
        workingModel = ModelManager_createDefaultModel(activeModelIndex);
    }
    dirty = false;
}

void openValue(uint8_t timerIndex, ModelTimerValueKind kind) {
    valueTimerIndex = timerIndex;
    valueKind = kind;
    navigate(SCREEN_MODEL_TIMER_VALUE_EDIT);
}

void save() {
    if (dirty) {
        ModelManager_saveModelToStorage(activeModelIndex, workingModel);
        SharedState_setActiveModel(workingModel, activeModelIndex);
        ModelTimer_configure(workingModel.timer, workingModel.timer2, true);
        dirty = false;
    }
    navigate(SCREEN_SETTINGS_TRANSMITTER);
}

void adjustValue(int direction) {
    ModelTimerConfig &timer = timerConfig(valueTimerIndex);
    if (valueKind == MODEL_TIMER_VALUE_MODE) {
        timer.mode = timer.mode == MODEL_TIMER_COUNT_UP
            ? MODEL_TIMER_COUNT_DOWN
            : MODEL_TIMER_COUNT_UP;
    } else if (valueKind == MODEL_TIMER_VALUE_DURATION) {
        timer.durationSeconds = (uint16_t)constrain(
            (int)timer.durationSeconds + direction * 60,
            60,
            3600
        );
    } else if (valueKind == MODEL_TIMER_VALUE_AUTO_START) {
        timer.throttleAutoStart = !timer.throttleAutoStart;
    }
    dirty = true;
    redraw();
}

void activateRow(int row) {
    if (row < 0 || row >= ROW_COUNT) return;
    const uint8_t timerIndex = row / ROWS_PER_TIMER;
    const int property = row % ROWS_PER_TIMER;
    if (property == 0) {
        valueTimerIndex = timerIndex;
        valueKind = MODEL_TIMER_VALUE_MODE;
        adjustValue(1);
    } else if (property == 1) {
        openValue(timerIndex, MODEL_TIMER_VALUE_DURATION);
    } else if (property == 2) {
        valueTimerIndex = timerIndex;
        valueKind = MODEL_TIMER_VALUE_AUTO_START;
        adjustValue(1);
    } else {
        ModelTimer_reset(timerIndex);
        redraw();
    }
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
    if (itemIndex != 1) return false;
    loadWorking();
    selected = 0;
    navigate(SCREEN_MODEL_TIMER_SETTINGS);
    return true;
}

bool ModelTimerEditor_ownsScreen(UiScreen screen) {
    return screen == SCREEN_MODEL_TIMER_SETTINGS ||
        screen == SCREEN_MODEL_TIMER_VALUE_EDIT;
}

void ModelTimerEditor_render(UiScreen screen) {
    if (screen == SCREEN_MODEL_TIMER_SETTINGS) {
        ModelTimerSettingsView_show(workingModel, selected);
    } else if (screen == SCREEN_MODEL_TIMER_VALUE_EDIT) {
        ModelTimerSettingsView_showValue(
            workingModel,
            valueTimerIndex,
            valueKind
        );
    }
}

void ModelTimerEditor_handleBack(UiScreen screen) {
    if (screen == SCREEN_MODEL_TIMER_VALUE_EDIT) {
        navigate(SCREEN_MODEL_TIMER_SETTINGS);
    } else {
        save();
    }
}

void ModelTimerEditor_handleInput(
    UiScreen screen,
    bool left,
    bool right,
    bool up,
    bool down,
    bool mid
) {
    if (left) {
        ModelTimerEditor_handleBack(screen);
        return;
    }
    if (screen == SCREEN_MODEL_TIMER_VALUE_EDIT) {
        if (up || right) adjustValue(1);
        else if (down) adjustValue(-1);
        else if (mid) navigate(SCREEN_MODEL_TIMER_SETTINGS);
        return;
    }
    if (up) selected = selected <= 0 ? ROW_COUNT - 1 : selected - 1;
    else if (down) selected = selected >= ROW_COUNT - 1 ? 0 : selected + 1;
    if (up || down) redraw();
    else if (mid || right) activateRow(selected);
}

void ModelTimerEditor_handleTouch(UiScreen screen, int itemOrAction) {
    if (itemOrAction == UI_GLOBAL_ACTION_SAVE) {
        if (screen == SCREEN_MODEL_TIMER_SETTINGS) save();
        return;
    }
    if (screen == SCREEN_MODEL_TIMER_VALUE_EDIT) {
        if (itemOrAction == UI_VALUE_ACTION_DECREMENT) adjustValue(-1);
        else if (itemOrAction == UI_VALUE_ACTION_INCREMENT) adjustValue(1);
        else if (itemOrAction == UI_VALUE_ACTION_SAVE) {
            navigate(SCREEN_MODEL_TIMER_SETTINGS);
        }
        return;
    }
    if (itemOrAction >= 0 && itemOrAction < ROW_COUNT) {
        selected = itemOrAction;
        activateRow(selected);
    }
}

void ModelTimerEditor_handleFocus(UiScreen screen, int itemIndex) {
    if (
        screen == SCREEN_MODEL_TIMER_SETTINGS &&
        itemIndex >= 0 && itemIndex < ROW_COUNT
    ) {
        selected = itemIndex;
    }
}
