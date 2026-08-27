#include "RadioInputMap.h"

#include "HardwareGpioMap.h"

const char *RadioInputMap_functionName(RadioInputFunction function) {
    switch (function) {
        case RADIO_INPUT_STEERING:    return "STEERING";
        case RADIO_INPUT_THROTTLE:    return "THROTTLE";
        case RADIO_INPUT_ANALOG:      return "ANALOG";
        case RADIO_INPUT_SWITCH_2POS: return "2-POS SWITCH";
        case RADIO_INPUT_SWITCH_3POS_ANALOG:
            return "3-POS ANALOG";
        case RADIO_INPUT_SWITCH_3POS_DIGITAL:
            return "3-POS DIGITAL";
        case RADIO_INPUT_BUTTON:      return "BUTTON";
        case RADIO_INPUT_THROTTLE_HOLD_BUTTON:
            return "THROTTLE HOLD BTN";
        case RADIO_INPUT_DRIVE_MODE_BUTTON:
            return "DRIVE MODE BTN";
        case RADIO_INPUT_DRIVE_MODE_3POS_ANALOG:
            return "DRIVE MODE 3-POS ADC";
        case RADIO_INPUT_DRIVE_MODE_3POS_DIGITAL:
            return "DRIVE MODE 3-POS DIG";
        case RADIO_INPUT_BRAKE_ABS_BUTTON:
            return "BRAKE ABS BTN";
        case RADIO_INPUT_ARM_SWITCH:
            return "ARM SWITCH";
        case RADIO_INPUT_DISABLED:
        default:                      return "DISABLED";
    }
}

const char *RadioInputMap_sourceName(ChannelSource source) {
    static const char *NAMES[RADIO_INPUT_SLOT_COUNT] = {
        "AUX1", "AUX2", "AUX3", "AUX4",
        "AUX5", "AUX6", "AUX7", "AUX8",
        "INPUT9", "INPUT10", "INPUT11", "INPUT12",
        "INPUT13", "INPUT14", "INPUT15", "INPUT16"
    };
    const int8_t slot = RadioInputMap_sourceToSlot(source);
    if (slot >= 0) return NAMES[slot];
    if (source == SRC_LOGICAL_MIX) return "LOGIC MIX";
    return "NONE";
}

bool RadioInputMap_isAnalog(RadioInputFunction function) {
    return function == RADIO_INPUT_STEERING ||
        function == RADIO_INPUT_THROTTLE ||
        function == RADIO_INPUT_ANALOG ||
        function == RADIO_INPUT_SWITCH_3POS_ANALOG ||
        function == RADIO_INPUT_DRIVE_MODE_3POS_ANALOG;
}

bool RadioInputMap_isDigital(RadioInputFunction function) {
    return function == RADIO_INPUT_SWITCH_2POS ||
        function == RADIO_INPUT_SWITCH_3POS_DIGITAL ||
        function == RADIO_INPUT_BUTTON ||
        function == RADIO_INPUT_THROTTLE_HOLD_BUTTON ||
        function == RADIO_INPUT_DRIVE_MODE_BUTTON ||
        function == RADIO_INPUT_DRIVE_MODE_3POS_DIGITAL ||
        function == RADIO_INPUT_BRAKE_ABS_BUTTON ||
        function == RADIO_INPUT_ARM_SWITCH;
}

bool RadioInputMap_isSystemAction(RadioInputFunction function) {
    return function == RADIO_INPUT_THROTTLE_HOLD_BUTTON ||
        function == RADIO_INPUT_DRIVE_MODE_BUTTON ||
        function == RADIO_INPUT_DRIVE_MODE_3POS_ANALOG ||
        function == RADIO_INPUT_DRIVE_MODE_3POS_DIGITAL ||
        function == RADIO_INPUT_BRAKE_ABS_BUTTON;
}

bool RadioInputMap_usesSecondaryGpio(RadioInputFunction function) {
    return function == RADIO_INPUT_SWITCH_3POS_DIGITAL ||
        function == RADIO_INPUT_DRIVE_MODE_3POS_DIGITAL;
}

bool RadioInputMap_isSupportedGpio(int8_t gpio) {
    return gpio == -1 || gpio == RADIO_INPUT_GPIO_TOUCH ||
        HardwareGpioMap_isAssignableInput(gpio);
}

bool RadioInputMap_isAnalogCapableGpio(int8_t gpio) {
    return HardwareGpioMap_isAnalogInput(gpio);
}

bool RadioInputMap_isFunctionSupportedOnGpio(
    int8_t gpio,
    RadioInputFunction function
) {
    if (function == RADIO_INPUT_DISABLED || gpio == -1) return true;
    if (gpio == RADIO_INPUT_GPIO_TOUCH) {
        return function == RADIO_INPUT_SWITCH_2POS ||
            function == RADIO_INPUT_SWITCH_3POS_ANALOG ||
            function == RADIO_INPUT_DRIVE_MODE_3POS_ANALOG ||
            function == RADIO_INPUT_BUTTON ||
            function == RADIO_INPUT_THROTTLE_HOLD_BUTTON ||
            function == RADIO_INPUT_DRIVE_MODE_BUTTON ||
            function == RADIO_INPUT_BRAKE_ABS_BUTTON;
    }
    if (!RadioInputMap_isSupportedGpio(gpio)) return false;
    return !RadioInputMap_isAnalog(function) ||
        RadioInputMap_isAnalogCapableGpio(gpio);
}

uint8_t RadioInputMap_gpioOptionCount() {
    return HardwareGpioMap_inputOptionCount() + 2;
}

int8_t RadioInputMap_gpioOptionAt(uint8_t index) {
    if (index == 0) return -1;
    if (index == 1) return RADIO_INPUT_GPIO_TOUCH;
    return HardwareGpioMap_inputOptionAt(index - 2);
}

int8_t RadioInputMap_findFunction(
    const RadioControlSettings &settings,
    RadioInputFunction function
) {
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        if (settings.inputs[slot].function == function) return slot;
    }
    return -1;
}

int8_t RadioInputMap_sourceToSlot(ChannelSource source) {
    const int value = (int)source;
    if (value >= (int)SRC_AUX_1 && value <= (int)SRC_AUX_8) {
        return (int8_t)(value - (int)SRC_AUX_1);
    }
    if (value >= (int)SRC_INPUT_9 && value <= (int)SRC_INPUT_16) {
        return (int8_t)(8 + value - (int)SRC_INPUT_9);
    }
    return -1;
}

ChannelSource RadioInputMap_slotToSource(uint8_t slot) {
    if (slot >= RADIO_INPUT_SLOT_COUNT) return SRC_NONE;
    if (slot < 8) return (ChannelSource)((int)SRC_AUX_1 + slot);
    return (ChannelSource)((int)SRC_INPUT_9 + slot - 8);
}
