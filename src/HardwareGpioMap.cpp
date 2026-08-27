#include "HardwareGpioMap.h"

namespace {

// ESP32-S3 pins left after the SourceTX board wiring reserves display, touch, I2C, CRSF, feedback,
// navigation, USB, UART recovery and flash/PSRAM pins.
constexpr int8_t INPUT_PINS[] = {
    1, 4, 5, 6, 15, 16, 17, 18,
    21, 33, 40, 41, 45, 46, 47, 48
};

constexpr int8_t ANALOG_PINS[] = {
    1, 4, 5, 6, 15, 16, 17, 18
};

constexpr int8_t OUTPUT_PINS[] = {
    1, 4, 5, 6, 15, 16, 17, 18,
    21, 33, 34, 40, 41, 45, 46, 47, 48
};

constexpr int8_t BOOT_STRAP_PINS[] = {45, 46};

template <size_t Size>
bool contains(const int8_t (&pins)[Size], int8_t gpio) {
    for (int8_t pin : pins) {
        if (pin == gpio) return true;
    }
    return false;
}

}  // namespace

uint8_t HardwareGpioMap_inputOptionCount() {
    return sizeof(INPUT_PINS) / sizeof(INPUT_PINS[0]);
}

int8_t HardwareGpioMap_inputOptionAt(uint8_t index) {
    return index < HardwareGpioMap_inputOptionCount() ? INPUT_PINS[index] : -1;
}

bool HardwareGpioMap_isAssignableInput(int8_t gpio) {
    return contains(INPUT_PINS, gpio);
}

bool HardwareGpioMap_isAnalogInput(int8_t gpio) {
    return contains(ANALOG_PINS, gpio);
}

bool HardwareGpioMap_isBootStrap(int8_t gpio) {
    return contains(BOOT_STRAP_PINS, gpio);
}

uint8_t HardwareGpioMap_outputOptionCount() {
    return sizeof(OUTPUT_PINS) / sizeof(OUTPUT_PINS[0]);
}

int8_t HardwareGpioMap_outputOptionAt(uint8_t index) {
    return index < HardwareGpioMap_outputOptionCount() ? OUTPUT_PINS[index] : -1;
}

bool HardwareGpioMap_isAssignableOutput(int8_t gpio) {
    return contains(OUTPUT_PINS, gpio);
}

bool HardwareGpioMap_isSafePeripheralPin(int8_t gpio) {
    if (gpio < 1 || gpio > 48) return false;
    // GPIO19/20 are the native USB D-/D+ recovery transport. GPIO26-32 are occupied by the module's embedded
    // flash/PSRAM interface.
    if (gpio == 19 || gpio == 20 || (gpio >= 26 && gpio <= 32) ||
        gpio == 45 || gpio == 46) return false;
    return true;
}
