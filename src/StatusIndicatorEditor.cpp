#include "StatusIndicatorEditor.h"

#include <stdio.h>
#include <string.h>

#include "HardwareGpioMap.h"
#include "HardwareProvisioningManager.h"
#include "FeedbackController.h"
#include "ModelManager.h"
#include "StatusIndicatorController.h"
#include "StatusIndicatorSettings.h"
#include "UiManager.h"
#include "UiTabbedMenuView.h"

namespace {

StatusIndicatorEditor_RedrawFn redrawFn = nullptr;
StatusIndicatorSettings working;
int selected = 0;
bool dirty = false;

constexpr uint8_t PIN_OPTION_CAPACITY = 18;
char pinOptions[3][256] = {{0}};
int8_t pinValues[3][PIN_OPTION_CAPACITY] = {{-1}};
uint8_t pinOptionCounts[3] = {0, 0, 0};

bool inputUsesPin(int8_t gpio) {
    const RadioControlSettings controls =
        ModelManager_getRadioControlSettings();
    for (const RadioInputSlotSettings &input : controls.inputs) {
        if (input.gpio == gpio || input.secondaryGpio == gpio) return true;
    }
    return false;
}

bool usedByOtherIndicatorPin(const int8_t *target, int8_t gpio) {
    if (gpio < 0) return false;
    if (working.mode == STATUS_INDICATOR_RGB_PWM) {
        const int8_t *pins[] = {
            &working.redPin,
            &working.greenPin,
            &working.bluePin
        };
        for (const int8_t *pin : pins) {
            if (pin != target && *pin == gpio) return true;
        }
    }
    return false;
}

void cyclePin(int8_t &pin, int direction) {
    const int optionCount = HardwareGpioMap_outputOptionCount() + 1;
    int current = 0;
    for (int index = 1; index < optionCount; index++) {
        if (HardwareGpioMap_outputOptionAt(index - 1) == pin) current = index;
    }
    for (int attempts = 0; attempts < optionCount; attempts++) {
        current = (current + (direction > 0 ? 1 : optionCount - 1)) %
            optionCount;
        const int8_t candidate = current == 0
            ? -1
            : HardwareGpioMap_outputOptionAt(current - 1);
        if (candidate < 0 ||
            (!HardwareProvisioningManager_isCoreOrCrsfPin(candidate) &&
             !inputUsesPin(candidate) &&
             !FeedbackController_usesPin(candidate) &&
             !usedByOtherIndicatorPin(&pin, candidate))) {
            pin = candidate;
            return;
        }
    }
}

void appendPinOption(uint8_t list, const char *label, int8_t value) {
    if (list >= 3 || pinOptionCounts[list] >= PIN_OPTION_CAPACITY) return;
    const size_t used = strlen(pinOptions[list]);
    const int written = snprintf(
        pinOptions[list] + used,
        sizeof(pinOptions[list]) - used,
        "%s%s",
        pinOptionCounts[list] == 0 ? "" : "\n",
        label
    );
    if (written < 0 ||
        (size_t)written >= sizeof(pinOptions[list]) - used) return;
    pinValues[list][pinOptionCounts[list]++] = value;
}

int buildPinOptions(uint8_t list, const int8_t *target) {
    if (list >= 3 || target == nullptr) return 0;
    pinOptions[list][0] = '\0';
    pinOptionCounts[list] = 0;
    appendPinOption(list, "NOT SET", -1);
    int selectedOption = 0;
    for (uint8_t index = 0;
         index < HardwareGpioMap_outputOptionCount();
         index++) {
        const int8_t gpio = HardwareGpioMap_outputOptionAt(index);
        if (gpio != *target &&
            (HardwareProvisioningManager_isCoreOrCrsfPin(gpio) ||
             inputUsesPin(gpio) || FeedbackController_usesPin(gpio) ||
             usedByOtherIndicatorPin(target, gpio))) continue;
        char label[20];
        snprintf(
            label,
            sizeof(label),
            HardwareGpioMap_isBootStrap(gpio) ? "GPIO %d *" : "GPIO %d",
            gpio
        );
        appendPinOption(list, label, gpio);
        if (gpio == *target) selectedOption = pinOptionCounts[list] - 1;
    }
    return selectedOption;
}

int8_t pinForOption(uint8_t list, int option) {
    if (list >= 3 || option < 0 || option >= pinOptionCounts[list]) return -1;
    return pinValues[list][option];
}

void applyPreview() {
    StatusIndicatorController_configure(working);
}

int rowCount() {
    if (working.mode == STATUS_INDICATOR_MONO) return 4;
    if (working.mode == STATUS_INDICATOR_RGB_PWM) return 6;
    if (working.mode == STATUS_INDICATOR_RGB_ADDRESSABLE) return 3;
    return 1;
}

void loadWorking() {
    if (!StatusIndicatorSettings_load(working)) {
        working = StatusIndicatorSettings_defaults();
    }
    selected = 0;
    dirty = false;
}

bool saveWorking() {
    if (!dirty) return true;
    if (!StatusIndicatorSettings_save(working)) return false;
    StatusIndicatorController_configure(working);
    dirty = false;
    return true;
}

void adjustRow(int row, int direction) {
    if (row == 0) {
        int mode = (int)working.mode + (direction > 0 ? 1 : -1);
        if (mode < (int)STATUS_INDICATOR_OFF) {
            mode = STATUS_INDICATOR_RGB_ADDRESSABLE;
        }
        if (mode > (int)STATUS_INDICATOR_RGB_ADDRESSABLE) {
            mode = STATUS_INDICATOR_OFF;
        }
        working.mode = (StatusIndicatorMode)mode;
        selected = 0;
    } else if (working.mode == STATUS_INDICATOR_MONO) {
        if (row == 1) cyclePin(working.monoPin, direction);
        else if (row == 2) working.activeHigh = !working.activeHigh;
        else if (row == 3) working.brightnessPercent = (uint8_t)constrain(
            (int)working.brightnessPercent + direction * 10, 10, 100
        );
    } else if (working.mode == STATUS_INDICATOR_RGB_PWM) {
        if (row == 1) cyclePin(working.redPin, direction);
        else if (row == 2) cyclePin(working.greenPin, direction);
        else if (row == 3) cyclePin(working.bluePin, direction);
        else if (row == 4) working.activeHigh = !working.activeHigh;
        else if (row == 5) working.brightnessPercent = (uint8_t)constrain(
            (int)working.brightnessPercent + direction * 10, 10, 100
        );
    } else if (working.mode == STATUS_INDICATOR_RGB_ADDRESSABLE) {
        if (row == 1) cyclePin(working.monoPin, direction);
        else if (row == 2) working.brightnessPercent = (uint8_t)constrain(
            (int)working.brightnessPercent + direction * 10, 10, 100
        );
    }
    dirty = true;
    applyPreview();
    if (redrawFn != nullptr) redrawFn();
}

}  // namespace

void StatusIndicatorEditor_begin(StatusIndicatorEditor_RedrawFn redraw) {
    redrawFn = redraw;
}

void StatusIndicatorEditor_openEmbedded() {
    loadWorking();
}

bool StatusIndicatorEditor_saveEmbedded() {
    return saveWorking();
}

int StatusIndicatorEditor_rowCount() { return rowCount(); }

void StatusIndicatorEditor_render() {
    static char labels[6][44];
    static const char *items[6];
    snprintf(labels[0], sizeof(labels[0]), "LED TYPE");
    int count = rowCount();
    UiInlineDropdownSpec dropdowns[5];
    int dropdownCount = 0;
    UiInlineSliderSpec slider;
    int sliderCount = 0;
    dropdowns[dropdownCount++] = {
        0,
        "OFF\nSINGLE LED\nRGB LED (3-CHANNEL)\nADDRESSABLE RGB (1-WIRE)",
        (int)working.mode,
        UI_STATUS_TYPE_BASE,
        220
    };
    if (working.mode == STATUS_INDICATOR_MONO) {
        snprintf(labels[1], sizeof(labels[1]), "OUTPUT PIN");
        snprintf(labels[2], sizeof(labels[2]), "ACTIVE LEVEL");
        snprintf(labels[3], sizeof(labels[3]), "BRIGHTNESS  %u%%",
            working.brightnessPercent);
        dropdowns[dropdownCount++] = {
            1, pinOptions[0], buildPinOptions(0, &working.monoPin),
            UI_STATUS_PIN_0_BASE, 170
        };
        dropdowns[dropdownCount++] = {
            2, "LOW\nHIGH", working.activeHigh ? 1 : 0,
            UI_STATUS_ACTIVE_BASE, 130
        };
        slider = {
            3, 10, 100, working.brightnessPercent, 10,
            UI_STATUS_BRIGHTNESS_BASE, 180
        };
        sliderCount = 1;
    } else if (working.mode == STATUS_INDICATOR_RGB_PWM) {
        snprintf(labels[1], sizeof(labels[1]), "RED PIN");
        snprintf(labels[2], sizeof(labels[2]), "GREEN PIN");
        snprintf(labels[3], sizeof(labels[3]), "BLUE PIN");
        snprintf(labels[4], sizeof(labels[4]), "COMMON LEVEL");
        snprintf(labels[5], sizeof(labels[5]), "BRIGHTNESS  %u%%",
            working.brightnessPercent);
        dropdowns[dropdownCount++] = {
            1, pinOptions[0], buildPinOptions(0, &working.redPin),
            UI_STATUS_PIN_0_BASE, 170
        };
        dropdowns[dropdownCount++] = {
            2, pinOptions[1], buildPinOptions(1, &working.greenPin),
            UI_STATUS_PIN_1_BASE, 170
        };
        dropdowns[dropdownCount++] = {
            3, pinOptions[2], buildPinOptions(2, &working.bluePin),
            UI_STATUS_PIN_2_BASE, 170
        };
        dropdowns[dropdownCount++] = {
            4, "COMMON ANODE\nCOMMON CATHODE",
            working.activeHigh ? 1 : 0,
            UI_STATUS_ACTIVE_BASE, 130
        };
        slider = {
            5, 10, 100, working.brightnessPercent, 10,
            UI_STATUS_BRIGHTNESS_BASE, 180
        };
        sliderCount = 1;
    } else if (working.mode == STATUS_INDICATOR_RGB_ADDRESSABLE) {
        snprintf(labels[1], sizeof(labels[1]), "DATA PIN");
        snprintf(labels[2], sizeof(labels[2]), "BRIGHTNESS  %u%%",
            working.brightnessPercent);
        dropdowns[dropdownCount++] = {
            1, pinOptions[0], buildPinOptions(0, &working.monoPin),
            UI_STATUS_PIN_0_BASE, 170
        };
        slider = {
            2, 10, 100, working.brightnessPercent, 10,
            UI_STATUS_BRIGHTNESS_BASE, 180
        };
        sliderCount = 1;
    }
    for (int index = 0; index < count; index++) items[index] = labels[index];
    const bool bootstrapPin =
        HardwareGpioMap_isBootStrap(working.monoPin) ||
            HardwareGpioMap_isBootStrap(working.redPin) ||
            HardwareGpioMap_isBootStrap(working.greenPin) ||
            HardwareGpioMap_isBootStrap(working.bluePin);
    const char *footer = bootstrapPin
            ? "* GPIO45/46 MUST NOT BE FORCED AT BOOT"
            : (working.mode == STATUS_INDICATOR_RGB_PWM
                ? "3-CHANNEL MODE IS FOR A 4-LEAD RGB LED"
                : working.mode == STATUS_INDICATOR_RGB_ADDRESSABLE
                    ? "ONE DATA WIRE / WS2811-WS2812"
                    : "STEADY NORMAL / WARNINGS BLINK");
    static const char *const tabs[] = {
        "DISPLAY", "VIBRATION", "SOUND", "LED", "TIME"
    };
    UiTabbedMenuView_setNextLandscapeTabGap(5);
    UiManager_showTabbedMenuWithControls(
        "SYSTEM SETTINGS", tabs, 5, 3, -1,
        items, count, selected, footer,
        dropdowns, dropdownCount,
        sliderCount > 0 ? &slider : nullptr, sliderCount
    );
}

void StatusIndicatorEditor_handleTouch(int itemIndex) {
    if (itemIndex >= UI_STATUS_TYPE_BASE &&
        itemIndex <= UI_STATUS_TYPE_BASE +
            (int)STATUS_INDICATOR_RGB_ADDRESSABLE) {
        working.mode = (StatusIndicatorMode)(itemIndex - UI_STATUS_TYPE_BASE);
        selected = 0;
    } else if (itemIndex >= UI_STATUS_PIN_0_BASE &&
        itemIndex < UI_STATUS_PIN_0_BASE + PIN_OPTION_CAPACITY) {
        const int8_t pin = pinForOption(
            0, itemIndex - UI_STATUS_PIN_0_BASE);
        if (working.mode == STATUS_INDICATOR_RGB_PWM) {
            working.redPin = pin;
        } else working.monoPin = pin;
    } else if (itemIndex >= UI_STATUS_PIN_1_BASE &&
        itemIndex < UI_STATUS_PIN_1_BASE + PIN_OPTION_CAPACITY) {
        working.greenPin = pinForOption(
            1, itemIndex - UI_STATUS_PIN_1_BASE);
    } else if (itemIndex >= UI_STATUS_PIN_2_BASE &&
        itemIndex < UI_STATUS_PIN_2_BASE + PIN_OPTION_CAPACITY) {
        working.bluePin = pinForOption(
            2, itemIndex - UI_STATUS_PIN_2_BASE);
    } else if (itemIndex >= UI_STATUS_ACTIVE_BASE &&
        itemIndex < UI_STATUS_ACTIVE_BASE + 2) {
        working.activeHigh = itemIndex - UI_STATUS_ACTIVE_BASE == 1;
    } else if (itemIndex >= UI_STATUS_BRIGHTNESS_BASE &&
        itemIndex <= UI_STATUS_BRIGHTNESS_BASE + 100) {
        working.brightnessPercent = (uint8_t)constrain(
            itemIndex - UI_STATUS_BRIGHTNESS_BASE, 10, 100);
        dirty = true;
        applyPreview();
        char label[44];
        snprintf(label, sizeof(label), "BRIGHTNESS  %u%%",
            working.brightnessPercent);
        UiManager_updateTabbedMenuItemText(rowCount() - 1, label);
        return;
    } else if (itemIndex >= 0 && itemIndex < rowCount()) {
        selected = itemIndex;
        UiTabbedMenuView_openDropdownForItem(itemIndex);
        return;
    } else return;

    dirty = true;
    applyPreview();
    if (redrawFn != nullptr) redrawFn();
}

void StatusIndicatorEditor_handleEmbeddedInput(
    bool up,
    bool down,
    bool mid
) {
    const int count = rowCount();
    if (up) selected = selected <= 0 ? count - 1 : selected - 1;
    else if (down) selected = selected >= count - 1 ? 0 : selected + 1;
    else if (mid) {
        const bool brightnessRow =
            (working.mode == STATUS_INDICATOR_MONO && selected == 3) ||
            (working.mode == STATUS_INDICATOR_RGB_PWM && selected == 5) ||
            (working.mode == STATUS_INDICATOR_RGB_ADDRESSABLE && selected == 2);
        if (brightnessRow) adjustRow(selected, 1);
        else UiTabbedMenuView_openDropdownForItem(selected);
        return;
    }
    if ((up || down) && redrawFn != nullptr) redrawFn();
}

void StatusIndicatorEditor_handleFocus(int itemIndex) {
    if (itemIndex >= 0 && itemIndex < rowCount()) selected = itemIndex;
}
