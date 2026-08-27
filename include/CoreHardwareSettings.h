#ifndef CORE_HARDWARE_SETTINGS_H
#define CORE_HARDWARE_SETTINGS_H

#include <stdint.h>

// Reference-board defaults; Companion profiles may override them before boot.
struct CoreHardwareSettings {
    int8_t displayMosiPin = 7;
    int8_t displaySclkPin = 2;
    int8_t displayMisoPin = -1;
    int8_t displayCsPin = 14;
    int8_t displayDcPin = 13;
    int8_t displayResetPin = 10;
    int8_t displayBacklightPin = 3;

    int8_t i2cSdaPin = 8;
    int8_t i2cSclPin = 9;
    int8_t touchInterruptPin = 12;
    int8_t touchResetPin = 11;
    uint8_t touchAddress = 0x38;
    uint8_t ina219Address = 0x40;

    int8_t navigationUpPin = 35;
    int8_t navigationDownPin = 36;
    int8_t navigationLeftPin = 37;
    int8_t navigationRightPin = 38;
    int8_t navigationConfirmPin = 39;
};

CoreHardwareSettings CoreHardwareSettings_defaults();
bool CoreHardwareSettings_validate(
    const CoreHardwareSettings &settings,
    char *error,
    uint16_t errorCapacity
);
bool CoreHardwareSettings_begin();
const CoreHardwareSettings &CoreHardwareSettings_current();
bool CoreHardwareSettings_load(CoreHardwareSettings &out);
bool CoreHardwareSettings_save(const CoreHardwareSettings &settings);
bool CoreHardwareSettings_clear();

#endif
