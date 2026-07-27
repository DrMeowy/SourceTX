#include "InputMapEditor.h"

#include <stdio.h>

#include "ModelManager.h"
#include "RadioInputMap.h"
#include "SharedState.h"
#include "TouchControlManager.h"
#include "UiChannelEditorView.h"
#include "UiManager.h"

namespace {

InputMapEditor_SetScreenFn setScreen = nullptr;
InputMapEditor_RedrawFn redraw = nullptr;
RadioControlSettings workingInputs;
ModelConfig workingModel;
uint8_t workingModelIndex = 1;
int selectedChannel = 0;
int selectedField = 0;
bool channelFocused = true;
bool dirty = false;

const UiValueEditorActions EDIT_ACTIONS = {"-", "", "+"};

void draw() {
    if (redraw != nullptr) redraw();
}

void navigate(UiScreen screen) {
    if (setScreen != nullptr) setScreen(screen);
    draw();
}

void reload() {
    workingInputs = ModelManager_getRadioControlSettings();
    if (!SharedState_getActiveModel(
            workingModel,
            workingModelIndex
        )) {
        workingModelIndex = 1;
        workingModel = ModelManager_createDefaultModel(workingModelIndex);
    }
    dirty = false;
}

void showEdit() {
    const ChannelSource source = workingModel.channels[selectedChannel].source;
    const int8_t slot = RadioInputMap_sourceToSlot(source);
    char gpio[12];

    const char *function = "--";
    if (slot < 0) {
        snprintf(gpio, sizeof(gpio), "--");
    } else {
        const RadioInputSlotSettings &input = workingInputs.inputs[slot];
        if (input.gpio == RADIO_INPUT_GPIO_TOUCH) {
            snprintf(gpio, sizeof(gpio), "TOUCH");
        } else if (input.gpio < 0) snprintf(gpio, sizeof(gpio), "UNASSIGNED");
        else snprintf(gpio, sizeof(gpio), "GPIO %d", input.gpio);
        function = RadioInputMap_functionName(input.function);
    }

    UiValueEditorField fields[] = {
        {"INPUT", RadioInputMap_sourceName(source), 0, false},
        {"GPIO", gpio, 0, false},
        {"FUNCTION", function, 0, false}
    };
    UiManager_showChannelEditor(
        "CHANNEL MAP",
        selectedChannel,
        channelFocused,
        fields,
        3,
        selectedField,
        EDIT_ACTIONS
    );
}

void clearDuplicateRole(int8_t selectedSlot, RadioInputFunction function) {
    if (function != RADIO_INPUT_STEERING &&
        function != RADIO_INPUT_THROTTLE) return;
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        if (slot != selectedSlot &&
            workingInputs.inputs[slot].function == function) {
            workingInputs.inputs[slot].function =
                workingInputs.inputs[slot].gpio >= 0
                    ? RADIO_INPUT_ANALOG
                    : RADIO_INPUT_DISABLED;
        }
    }
}

void clearDuplicateGpio(int8_t selectedSlot, int8_t gpio) {
    if (gpio < 0 || gpio == RADIO_INPUT_GPIO_TOUCH) return;
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        if (slot != selectedSlot && workingInputs.inputs[slot].gpio == gpio) {
            workingInputs.inputs[slot].gpio = -1;
        }
    }
}

void adjustSource(int direction) {
    ChannelSource &source = workingModel.channels[selectedChannel].source;
    int value = RadioInputMap_sourceToSlot(source) + 1;  // NONE=0, AUX1=1
    constexpr int optionCount = RADIO_INPUT_SLOT_COUNT + 1;
    value = (value + (direction >= 0 ? 1 : -1) + optionCount) %
        optionCount;
    source = value == 0
        ? SRC_NONE
        : RadioInputMap_slotToSource(value - 1);
}

void adjust(int direction) {
    if (selectedField == 0) {
        adjustSource(direction);
        dirty = true;
        draw();
        return;
    }

    const int8_t slot = RadioInputMap_sourceToSlot(
        workingModel.channels[selectedChannel].source
    );
    if (slot < 0) return;
    RadioInputSlotSettings &input = workingInputs.inputs[slot];
    if (selectedField == 1) {
        input.gpio = RadioInputMap_cycleGpio(input.gpio, direction);
        clearDuplicateGpio(slot, input.gpio);
    } else {
        input.function = RadioInputMap_cycleFunction(
            input.function,
            direction
        );
        clearDuplicateRole(slot, input.function);
    }
    dirty = true;
    draw();
}

void persist() {
    if (!dirty) return;
    const bool inputsSaved =
        ModelManager_saveRadioControlSettings(workingInputs);
    const bool modelSaved = ModelManager_saveModelToStorage(
        workingModelIndex,
        workingModel
    );
    if (inputsSaved) workingInputs = ModelManager_getRadioControlSettings();
    if (inputsSaved) TouchControlManager_reconcile();
    if (modelSaved) {
        SharedState_setActiveModel(workingModel, workingModelIndex);
    }
    if (inputsSaved && modelSaved) dirty = false;
}

}  // namespace

void InputMapEditor_begin(
    InputMapEditor_SetScreenFn setScreenFn,
    InputMapEditor_RedrawFn redrawFn
) {
    setScreen = setScreenFn;
    redraw = redrawFn;
    reload();
    selectedChannel = 0;
    selectedField = 0;
    channelFocused = true;
}

bool InputMapEditor_ownsScreen(UiScreen screen) {
    return screen == SCREEN_BASIC_INPUT_MAP ||
        screen == SCREEN_BASIC_INPUT_EDIT;
}

void InputMapEditor_open() {
    reload();
    selectedChannel = 0;
    selectedField = 0;
    channelFocused = true;
    navigate(SCREEN_BASIC_INPUT_EDIT);
}

void InputMapEditor_render(UiScreen screen) {
    if (
        screen == SCREEN_BASIC_INPUT_MAP ||
        screen == SCREEN_BASIC_INPUT_EDIT
    ) showEdit();
}

void InputMapEditor_handleInput(
    UiScreen screen,
    bool up,
    bool down,
    bool right,
    bool mid
) {
    if (!InputMapEditor_ownsScreen(screen)) return;
    if (right) {
        if (channelFocused) {
            channelFocused = false;
            selectedField = 0;
        } else if (selectedField < 2) {
            selectedField++;
        } else {
            channelFocused = true;
        }
        draw();
    } else if (up || down) {
        if (channelFocused) {
            selectedChannel = (
                selectedChannel + (up ? 1 : CRSF_CHANNEL_COUNT - 1)
            ) % CRSF_CHANNEL_COUNT;
            draw();
        } else {
            adjust(up ? 1 : -1);
        }
    } else if (mid) {
        persist();
        navigate(SCREEN_SETTINGS_BASIC);
    }
}

void InputMapEditor_handleTouch(UiScreen screen, int actionOrFieldIndex) {
    if (!InputMapEditor_ownsScreen(screen)) return;
    if (
        actionOrFieldIndex >= UI_CHANNEL_EDITOR_ACTION_CHANNEL_BASE &&
        actionOrFieldIndex <
            UI_CHANNEL_EDITOR_ACTION_CHANNEL_BASE + CRSF_CHANNEL_COUNT
    ) {
        selectedChannel =
            actionOrFieldIndex - UI_CHANNEL_EDITOR_ACTION_CHANNEL_BASE;
        channelFocused = true;
        draw();
        return;
    }
    if (actionOrFieldIndex == UI_VALUE_ACTION_DECREMENT) {
        channelFocused = false;
        adjust(-1);
    }
    else if (actionOrFieldIndex == UI_VALUE_ACTION_INCREMENT) {
        channelFocused = false;
        adjust(1);
    }
    else if (actionOrFieldIndex == UI_VALUE_ACTION_SAVE) {
        persist();
        navigate(SCREEN_SETTINGS_BASIC);
    }
    else if (actionOrFieldIndex >= 0 && actionOrFieldIndex < 3) {
        selectedField = actionOrFieldIndex;
        channelFocused = false;
        draw();
    }
}

void InputMapEditor_handleFocus(UiScreen screen, int fieldIndex) {
    if (!InputMapEditor_ownsScreen(screen)) return;
    if (
        fieldIndex >= UI_CHANNEL_EDITOR_ACTION_CHANNEL_BASE &&
        fieldIndex <
            UI_CHANNEL_EDITOR_ACTION_CHANNEL_BASE + CRSF_CHANNEL_COUNT
    ) {
        selectedChannel = fieldIndex - UI_CHANNEL_EDITOR_ACTION_CHANNEL_BASE;
        channelFocused = true;
    } else if (fieldIndex >= 0 && fieldIndex < 3) {
        selectedField = fieldIndex;
        channelFocused = false;
    }
}

bool InputMapEditor_handleBack(UiScreen screen) {
    if (InputMapEditor_ownsScreen(screen)) {
        persist();
        return true;
    }
    return false;
}
