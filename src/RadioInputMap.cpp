#include "RadioInputMap.h"

namespace {

// ADC-capable, presently unreserved ESP32-S3 pins on this transmitter PCB.
// GPIO -1 means unassigned. Pins used by display, touch/I2C, CRSF, USB,
// navigation and the action button are deliberately excluded.
constexpr int8_t GPIO_OPTIONS[] = {
    -1,
    RADIO_INPUT_GPIO_TOUCH,
    1, 5, 6, 15, 16, 17, 18
};

}  // namespace

const char *RadioInputMap_functionName(RadioInputFunction function) {
    switch (function) {
        case RADIO_INPUT_STEERING:    return "STEERING";
        case RADIO_INPUT_THROTTLE:    return "THROTTLE";
        case RADIO_INPUT_ANALOG:      return "ANALOG";
        case RADIO_INPUT_SWITCH_2POS: return "2-POS SWITCH";
        case RADIO_INPUT_SWITCH_3POS: return "3-POS SWITCH";
        case RADIO_INPUT_BUTTON:      return "BUTTON";
        case RADIO_INPUT_DISABLED:
        default:                      return "DISABLED";
    }
}

const char *RadioInputMap_sourceName(ChannelSource source) {
    static const char *NAMES[RADIO_INPUT_SLOT_COUNT] = {
        "AUX1", "AUX2", "AUX3", "AUX4",
        "AUX5", "AUX6", "AUX7", "AUX8"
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
        function == RADIO_INPUT_SWITCH_3POS;
}

bool RadioInputMap_isDigital(RadioInputFunction function) {
    return function == RADIO_INPUT_SWITCH_2POS ||
        function == RADIO_INPUT_BUTTON;
}

bool RadioInputMap_isSupportedGpio(int8_t gpio) {
    for (int8_t option : GPIO_OPTIONS) {
        if (option == gpio) return true;
    }
    return false;
}

uint8_t RadioInputMap_gpioOptionCount() {
    return sizeof(GPIO_OPTIONS) / sizeof(GPIO_OPTIONS[0]);
}

int8_t RadioInputMap_gpioOptionAt(uint8_t index) {
    return index < RadioInputMap_gpioOptionCount() ? GPIO_OPTIONS[index] : -1;
}

int8_t RadioInputMap_cycleGpio(int8_t current, int direction) {
    int index = 0;
    for (uint8_t i = 0; i < RadioInputMap_gpioOptionCount(); i++) {
        if (GPIO_OPTIONS[i] == current) {
            index = i;
            break;
        }
    }
    const int count = RadioInputMap_gpioOptionCount();
    index = (index + (direction >= 0 ? 1 : -1) + count) % count;
    return GPIO_OPTIONS[index];
}

RadioInputFunction RadioInputMap_cycleFunction(
    RadioInputFunction current,
    int direction
) {
    constexpr int count = (int)RADIO_INPUT_BUTTON + 1;
    int value = (int)current;
    if (value < 0 || value >= count) value = 0;
    value = (value + (direction >= 0 ? 1 : -1) + count) % count;
    return (RadioInputFunction)value;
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
    const int value = (int)source - (int)SRC_AUX_1;
    return value >= 0 && value < RADIO_INPUT_SLOT_COUNT ? value : -1;
}

ChannelSource RadioInputMap_slotToSource(uint8_t slot) {
    if (slot >= RADIO_INPUT_SLOT_COUNT) return SRC_NONE;
    return (ChannelSource)((int)SRC_AUX_1 + slot);
}
