#include "InputMapEditor.h"

#include <stdio.h>
#include <string.h>

#include "HardwareGpioMap.h"
#include "HardwareProvisioningManager.h"
#include "ModelManager.h"
#include "InputCalibrationEditor.h"
#include "InputDiscoveryWizard.h"
#include "ModelInputReferences.h"
#include "RadioInputMap.h"
#include "SharedState.h"
#include "StatusIndicatorController.h"
#include "StartupPreflight.h"
#include "FeedbackController.h"
#include "TouchControlManager.h"
#include "UiInputMapView.h"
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

// All assignable GPIOs and touch controls, independent of slot count.
constexpr int SOURCE_OPTION_CAPACITY = 32;
constexpr int FUNCTION_OPTION_CAPACITY = (int)RADIO_INPUT_FUNCTION_COUNT;

struct SourceOption {
    // A slot selects an existing control; otherwise gpio selects a new one.
    int8_t slot = -1;
    int8_t gpio = -1;
};

char sourceOptionText[512] = {0};
char secondaryOptionText[384] = {0};
char functionOptionText[384] = {0};
SourceOption sourceOptionValues[SOURCE_OPTION_CAPACITY];
int8_t secondaryOptionValues[SOURCE_OPTION_CAPACITY] = {-1};
RadioInputFunction functionOptionValues[FUNCTION_OPTION_CAPACITY] = {
    RADIO_INPUT_DISABLED
};
int sourceOptionCount = 0;
int functionOptionCount = 0;
int selectedSourceOption = 0;
int secondaryOptionCount = 0;
int selectedSecondaryOption = 0;
int selectedFunctionOption = 0;

void appendOption(char *buffer, size_t bufferSize, const char *option) {
    if (buffer == nullptr || bufferSize == 0 || option == nullptr) return;
    const size_t used = strlen(buffer);
    if (used >= bufferSize - 1) return;
    snprintf(
        buffer + used,
        bufferSize - used,
        "%s%s",
        used == 0 ? "" : "\n",
        option
    );
}

int8_t slotForPrimaryGpio(int8_t gpio) {
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        if (workingInputs.inputs[slot].gpio == gpio) return slot;
    }
    return -1;
}

int8_t slotUsingGpio(int8_t gpio) {
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        const RadioInputSlotSettings &input = workingInputs.inputs[slot];
        if (input.gpio == gpio || input.secondaryGpio == gpio) return slot;
    }
    return -1;
}

int8_t firstFreeSlot() {
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        const RadioInputSlotSettings &input = workingInputs.inputs[slot];
        if (input.gpio == -1 && input.function == RADIO_INPUT_DISABLED) {
            return slot;
        }
    }
    return -1;
}

bool hasReusablePhysicalInput() {
    for (const RadioInputSlotSettings &input : workingInputs.inputs) {
        if (input.gpio >= 0 && input.function != RADIO_INPUT_DISABLED) {
            return true;
        }
    }
    return false;
}

int touchControlNumberForSlot(uint8_t inputSlot) {
    const TouchControlLayout layout = TouchControlManager_layout();
    int visibleNumber = 0;
    for (const TouchControlConfig &control : layout.controls) {
        if (!control.enabled) continue;
        visibleNumber++;
        if (control.inputSlot == inputSlot) return visibleNumber;
    }
    return 0;
}

bool uniqueFunctionUsedByOtherSlot(
    int8_t selectedSlot,
    RadioInputFunction function
) {
    const bool driveMode =
        function == RADIO_INPUT_DRIVE_MODE_BUTTON ||
        function == RADIO_INPUT_DRIVE_MODE_3POS_ANALOG ||
        function == RADIO_INPUT_DRIVE_MODE_3POS_DIGITAL;
    if (function != RADIO_INPUT_STEERING &&
        function != RADIO_INPUT_THROTTLE &&
        function != RADIO_INPUT_THROTTLE_HOLD_BUTTON &&
        function != RADIO_INPUT_BRAKE_ABS_BUTTON &&
        function != RADIO_INPUT_ARM_SWITCH &&
        !driveMode) return false;
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        if (slot == selectedSlot) continue;
        const RadioInputFunction other = workingInputs.inputs[slot].function;
        if (other == function) return true;
        if (driveMode && (
                other == RADIO_INPUT_DRIVE_MODE_BUTTON ||
                other == RADIO_INPUT_DRIVE_MODE_3POS_ANALOG ||
                other == RADIO_INPUT_DRIVE_MODE_3POS_DIGITAL
            )) return true;
    }
    return false;
}

void appendSourceOption(
    const char *label,
    int8_t slot,
    int8_t gpio,
    int8_t currentSlot
) {
    if (sourceOptionCount >= SOURCE_OPTION_CAPACITY) return;
    appendOption(sourceOptionText, sizeof(sourceOptionText), label);
    sourceOptionValues[sourceOptionCount] = {slot, gpio};
    if (slot >= 0 && slot == currentSlot) {
        selectedSourceOption = sourceOptionCount;
    }
    sourceOptionCount++;
}

void appendGpioOption(int8_t gpio, int8_t slot, int8_t currentSlot) {
    char label[28];
    if (HardwareGpioMap_isBootStrap(gpio)) {
        snprintf(label, sizeof(label), "GPIO %d  BOOT PIN", gpio);
    } else {
        snprintf(
            label,
            sizeof(label),
            "GPIO %d  %s",
            gpio,
            RadioInputMap_isAnalogCapableGpio(gpio) ? "ADC" : "DIGITAL"
        );
    }
    appendSourceOption(label, slot, gpio, currentSlot);
}

void formatGpioLabel(char *label, size_t size, int8_t gpio) {
    if (HardwareGpioMap_isBootStrap(gpio)) {
        snprintf(label, size, "GPIO %d  BOOT PIN", gpio);
    } else {
        snprintf(
            label,
            size,
            "GPIO %d  %s",
            gpio,
            RadioInputMap_isAnalogCapableGpio(gpio) ? "ADC" : "DIGITAL"
        );
    }
}

void buildSourceOptions(int8_t currentSlot) {
    sourceOptionText[0] = '\0';
    sourceOptionCount = 0;
    selectedSourceOption = 0;

    appendSourceOption("UNASSIGNED", -1, -1, currentSlot);

    // Touch controls sort before numbered GPIOs.
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        const int8_t gpio = workingInputs.inputs[slot].gpio;
        if (gpio != RADIO_INPUT_GPIO_TOUCH) continue;

        char label[24];
        const int controlNumber = touchControlNumberForSlot(slot);
        if (controlNumber > 0) {
            snprintf(label, sizeof(label), "TOUCH %d", controlNumber);
        } else {
            snprintf(label, sizeof(label), "TOUCH CONTROL");
        }
        appendSourceOption(label, slot, gpio, currentSlot);
    }

    // Existing and free GPIOs share one numerically sorted list.
    const bool canAllocate = firstFreeSlot() >= 0;
    const bool canRetarget = currentSlot >= 0 &&
        workingInputs.inputs[currentSlot].gpio >= 0;
    const bool canUseFreePin = canAllocate || canRetarget;

    for (uint8_t index = 0; index < RadioInputMap_gpioOptionCount(); index++) {
        const int8_t gpio = RadioInputMap_gpioOptionAt(index);
        if (gpio < 0) continue;
        const int8_t assignedSlot = slotForPrimaryGpio(gpio);
        if (assignedSlot >= 0) {
            appendGpioOption(gpio, assignedSlot, currentSlot);
        } else if (
            canUseFreePin &&
            slotUsingGpio(gpio) < 0 &&
            !HardwareProvisioningManager_isCoreOrCrsfPin(gpio) &&
            !StatusIndicatorController_usesPin(gpio) &&
            !FeedbackController_usesPin(gpio)
        ) {
            appendGpioOption(gpio, -1, currentSlot);
        }
    }
}

void buildSecondaryOptions(int8_t currentSlot) {
    secondaryOptionText[0] = '\0';
    secondaryOptionCount = 0;
    selectedSecondaryOption = 0;
    appendOption(
        secondaryOptionText,
        sizeof(secondaryOptionText),
        "UNASSIGNED"
    );
    secondaryOptionValues[secondaryOptionCount++] = -1;

    if (currentSlot < 0) return;
    const RadioInputSlotSettings &current = workingInputs.inputs[currentSlot];
    if (!RadioInputMap_usesSecondaryGpio(current.function)) return;

    for (uint8_t index = 0; index < RadioInputMap_gpioOptionCount(); index++) {
        const int8_t gpio = RadioInputMap_gpioOptionAt(index);
        if (gpio < 0 || gpio == current.gpio ||
            (HardwareProvisioningManager_isCoreOrCrsfPin(gpio) ||
             StatusIndicatorController_usesPin(gpio) ||
             FeedbackController_usesPin(gpio))) continue;
        const int8_t owner = slotUsingGpio(gpio);
        if (owner >= 0 &&
            !(owner == currentSlot && current.secondaryGpio == gpio)) {
            continue;
        }
        if (secondaryOptionCount >= SOURCE_OPTION_CAPACITY) break;
        char label[28];
        formatGpioLabel(label, sizeof(label), gpio);
        appendOption(
            secondaryOptionText,
            sizeof(secondaryOptionText),
            label
        );
        secondaryOptionValues[secondaryOptionCount] = gpio;
        if (gpio == current.secondaryGpio) {
            selectedSecondaryOption = secondaryOptionCount;
        }
        secondaryOptionCount++;
    }
}

void buildFunctionOptions(int8_t selectedSlot) {
    functionOptionText[0] = '\0';
    functionOptionCount = 0;
    selectedFunctionOption = 0;
    const RadioInputFunction current = selectedSlot >= 0
        ? workingInputs.inputs[selectedSlot].function
        : RADIO_INPUT_DISABLED;

    for (int value = (int)RADIO_INPUT_DISABLED;
         value < (int)RADIO_INPUT_FUNCTION_COUNT;
         value++) {
        const RadioInputFunction function = (RadioInputFunction)value;
        const int8_t gpio = selectedSlot >= 0
            ? workingInputs.inputs[selectedSlot].gpio
            : -1;
        if (!RadioInputMap_isFunctionSupportedOnGpio(gpio, function)) {
            continue;
        }
        // Show saved legacy actions so they can still be removed.
        if (RadioInputMap_isSystemAction(function) && function != current) {
            continue;
        }
        if (uniqueFunctionUsedByOtherSlot(selectedSlot, function)) continue;
        functionOptionValues[functionOptionCount] = function;
        appendOption(
            functionOptionText,
            sizeof(functionOptionText),
            RadioInputMap_functionName(function)
        );
        if (function == current) {
            selectedFunctionOption = functionOptionCount;
        }
        functionOptionCount++;
    }

    if (functionOptionCount == 0) {
        functionOptionValues[0] = RADIO_INPUT_DISABLED;
        snprintf(functionOptionText, sizeof(functionOptionText), "DISABLED");
        functionOptionCount = 1;
    }
}

void buildOptions() {
    const ChannelSource source = workingModel.channels[selectedChannel].source;
    const int8_t slot = RadioInputMap_sourceToSlot(source);
    buildSourceOptions(slot);
    buildFunctionOptions(slot);
    buildSecondaryOptions(slot);
}

int activeFieldCount() {
    const int8_t slot = RadioInputMap_sourceToSlot(
        workingModel.channels[selectedChannel].source
    );
    return slot >= 0 &&
        RadioInputMap_usesSecondaryGpio(workingInputs.inputs[slot].function)
        ? 3
        : 2;
}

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
    const bool sourceAssigned = slot >= 0 &&
        workingInputs.inputs[slot].gpio != -1;
    const bool digital3Pos = sourceAssigned &&
        RadioInputMap_usesSecondaryGpio(
            workingInputs.inputs[slot].function
        );
    const bool canCalibrate = sourceAssigned && (
        (RadioInputMap_isAnalog(workingInputs.inputs[slot].function) &&
         RadioInputMap_isAnalogCapableGpio(workingInputs.inputs[slot].gpio)) ||
        (digital3Pos && workingInputs.inputs[slot].secondaryGpio >= 0)
    );
    const bool canRunWizard = slot >= 0 || firstFreeSlot() >= 0 ||
        hasReusablePhysicalInput();
    buildOptions();
    UiManager_showInputMap(
        selectedChannel,
        selectedField,
        channelFocused,
        sourceOptionText,
        selectedSourceOption,
        functionOptionText,
        selectedFunctionOption,
        secondaryOptionText,
        selectedSecondaryOption,
        sourceAssigned,
        digital3Pos,
        canCalibrate,
        canRunWizard
    );
}

void applyOption(int field, int option) {
    buildOptions();
    if (field == 0) {
        if (option < 0 || option >= sourceOptionCount) return;
        const SourceOption selection = sourceOptionValues[option];
        if (selection.slot >= 0) {
            workingModel.channels[selectedChannel].source =
                RadioInputMap_slotToSource(selection.slot);
        } else if (selection.gpio < 0) {
            workingModel.channels[selectedChannel].source = SRC_NONE;
        } else {
            int8_t slot = RadioInputMap_sourceToSlot(
                workingModel.channels[selectedChannel].source
            );
            if (slot < 0 ||
                workingInputs.inputs[slot].gpio == RADIO_INPUT_GPIO_TOUCH) {
                slot = firstFreeSlot();
            }
            if (slot < 0) return;

            // A different ADC pin invalidates only the electrical calibration;
            // keep the role when retargeting an existing physical control.
            const RadioInputFunction function =
                workingInputs.inputs[slot].function;
            workingInputs.inputs[slot] = RadioInputSlotSettings();
            workingInputs.inputs[slot].gpio = selection.gpio;
            workingInputs.inputs[slot].function =
                RadioInputMap_isFunctionSupportedOnGpio(
                    selection.gpio,
                    function
                ) ? function : RADIO_INPUT_DISABLED;
            workingModel.channels[selectedChannel].source =
                RadioInputMap_slotToSource(slot);
        }
    } else if (field == 1) {
        const int8_t slot = RadioInputMap_sourceToSlot(
            workingModel.channels[selectedChannel].source
        );
        if (slot < 0) return;
        if (option < 0 || option >= functionOptionCount) return;
        RadioInputSlotSettings &input = workingInputs.inputs[slot];
        const RadioInputFunction next = functionOptionValues[option];
        if (input.function != next) input.calibratedInverted = false;
        input.function = next;
        if (!RadioInputMap_usesSecondaryGpio(next)) {
            input.secondaryGpio = -1;
        }
    } else if (field == 2) {
        const int8_t slot = RadioInputMap_sourceToSlot(
            workingModel.channels[selectedChannel].source
        );
        if (slot < 0 || option < 0 || option >= secondaryOptionCount) return;
        RadioInputSlotSettings &input = workingInputs.inputs[slot];
        if (!RadioInputMap_usesSecondaryGpio(input.function)) return;
        input.secondaryGpio = secondaryOptionValues[option];
        input.calibratedInverted = false;
    } else {
        return;
    }
    dirty = true;
    draw();
}

void adjust(int direction) {
    buildOptions();
    const int count = selectedField == 0
        ? sourceOptionCount
        : selectedField == 1
            ? functionOptionCount
            : secondaryOptionCount;
    const int current = selectedField == 0
        ? selectedSourceOption
        : selectedField == 1
            ? selectedFunctionOption
            : selectedSecondaryOption;
    if (count <= 0) return;
    const int next = (
        current + (direction >= 0 ? 1 : count - 1)
    ) % count;
    applyOption(selectedField, next);
}

bool persist() {
    if (!dirty) return true;
    if (!ModelManager_commitControlConfiguration(
            workingModelIndex,
            workingModel,
            workingInputs
        )) {
        UiManager_showRuntimeToast(
            "SAVE FAILED",
            "ROUTING TRANSACTION ROLLED BACK"
        );
        return false;
    }

    workingInputs = ModelManager_getRadioControlSettings();
    SharedState_getActiveModel(workingModel, workingModelIndex, 0);
    TouchControlManager_reconcile();
    dirty = false;
    return true;
}

}  // namespace

void InputMapEditor_begin(
    InputMapEditor_SetScreenFn setScreenFn,
    InputMapEditor_RedrawFn redrawFn
) {
    setScreen = setScreenFn;
    redraw = redrawFn;
    InputCalibrationEditor_begin(setScreenFn, redrawFn);
    InputDiscoveryWizard_begin(setScreenFn, redrawFn);
    reload();
    selectedChannel = 0;
    selectedField = 0;
    channelFocused = true;
}

bool InputMapEditor_ownsScreen(UiScreen screen) {
    return screen == SCREEN_BASIC_INPUT_MAP ||
        screen == SCREEN_BASIC_INPUT_EDIT ||
        InputCalibrationEditor_ownsScreen(screen) ||
        InputDiscoveryWizard_ownsScreen(screen);
}

void InputMapEditor_open() {
    reload();
    selectedChannel = 0;
    selectedField = 0;
    channelFocused = true;
    navigate(SCREEN_BASIC_INPUT_EDIT);
}

void InputMapEditor_render(UiScreen screen) {
    if (InputCalibrationEditor_takeFinished()) reload();
    if (InputDiscoveryWizard_takeFinished()) reload();
    if (InputDiscoveryWizard_ownsScreen(screen)) {
        InputDiscoveryWizard_render(screen);
        return;
    }
    if (InputCalibrationEditor_ownsScreen(screen)) {
        InputCalibrationEditor_render();
        return;
    }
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
    if (InputDiscoveryWizard_ownsScreen(screen)) {
        InputDiscoveryWizard_handleInput(screen, up, down, mid);
        return;
    }
    if (InputCalibrationEditor_ownsScreen(screen)) {
        InputCalibrationEditor_handleInput(up, down, right, mid);
        return;
    }
    if (right) {
        if (channelFocused) {
            channelFocused = false;
            selectedField = 0;
        } else if (selectedField < activeFieldCount() + 1) {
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
        } else if (selectedField < activeFieldCount()) {
            adjust(up ? 1 : -1);
        }
    } else if (mid && !channelFocused &&
        selectedField == activeFieldCount()) {
        if (!persist()) return;
        const int8_t slot = RadioInputMap_sourceToSlot(
            workingModel.channels[selectedChannel].source
        );
        if (slot >= 0) InputCalibrationEditor_open((uint8_t)slot);
    } else if (mid && !channelFocused &&
        selectedField == activeFieldCount() + 1) {
        if (!persist()) return;
        InputDiscoveryWizard_open((uint8_t)selectedChannel);
    } else if (mid) {
        if (!persist()) return;
        navigate(SCREEN_SETTINGS_BASIC);
    }
}

void InputMapEditor_handleTouch(UiScreen screen, int actionOrFieldIndex) {
    if (!InputMapEditor_ownsScreen(screen)) return;
    if (InputDiscoveryWizard_ownsScreen(screen)) {
        InputDiscoveryWizard_handleTouch(screen, actionOrFieldIndex);
        return;
    }
    if (InputCalibrationEditor_ownsScreen(screen)) {
        InputCalibrationEditor_handleTouch(actionOrFieldIndex);
        return;
    }
    if (actionOrFieldIndex == UI_INPUT_MAP_ACTION_CALIBRATE) {
        if (!persist()) return;
        const int8_t slot = RadioInputMap_sourceToSlot(
            workingModel.channels[selectedChannel].source
        );
        if (slot >= 0) InputCalibrationEditor_open((uint8_t)slot);
        return;
    }
    if (actionOrFieldIndex == UI_INPUT_MAP_ACTION_WIZARD) {
        if (!persist()) return;
        InputDiscoveryWizard_open((uint8_t)selectedChannel);
        return;
    }
    if (
        actionOrFieldIndex >= UI_INPUT_MAP_ACTION_CHANNEL_BASE &&
        actionOrFieldIndex <
            UI_INPUT_MAP_ACTION_CHANNEL_BASE + CRSF_CHANNEL_COUNT
    ) {
        selectedChannel =
            actionOrFieldIndex - UI_INPUT_MAP_ACTION_CHANNEL_BASE;
        channelFocused = true;
        draw();
        return;
    }
    if (UiInputMapView_isOptionAction(actionOrFieldIndex)) {
        selectedField = UiInputMapView_actionField(actionOrFieldIndex);
        channelFocused = false;
        applyOption(
            selectedField,
            UiInputMapView_actionOption(actionOrFieldIndex)
        );
    }
}

void InputMapEditor_handleFocus(UiScreen screen, int fieldIndex) {
    if (!InputMapEditor_ownsScreen(screen)) return;
    if (InputDiscoveryWizard_ownsScreen(screen)) {
        InputDiscoveryWizard_handleFocus(screen, fieldIndex);
        return;
    }
    if (InputCalibrationEditor_ownsScreen(screen)) {
        InputCalibrationEditor_handleFocus(fieldIndex);
        return;
    }
    if (
        fieldIndex >= UI_INPUT_MAP_ACTION_CHANNEL_BASE &&
        fieldIndex <
            UI_INPUT_MAP_ACTION_CHANNEL_BASE + CRSF_CHANNEL_COUNT
    ) {
        selectedChannel = fieldIndex - UI_INPUT_MAP_ACTION_CHANNEL_BASE;
        channelFocused = true;
    } else if (fieldIndex >= 0 &&
        fieldIndex <= activeFieldCount() + 1) {
        selectedField = fieldIndex;
        channelFocused = false;
    }
}

bool InputMapEditor_handleBack(UiScreen screen) {
    if (InputDiscoveryWizard_ownsScreen(screen)) {
        InputDiscoveryWizard_handleBack(screen);
        return false;
    }
    if (InputCalibrationEditor_ownsScreen(screen)) {
        InputCalibrationEditor_handleBack();
        return false;
    }
    if (InputMapEditor_ownsScreen(screen)) {
        return persist();
    }
    return false;
}

void InputMapEditor_refreshCalibrationLive(UiScreen screen) {
    if (InputCalibrationEditor_ownsScreen(screen)) {
        InputCalibrationEditor_refreshLive();
    }
}
