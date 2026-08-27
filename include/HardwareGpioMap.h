#ifndef HARDWARE_GPIO_MAP_H
#define HARDWARE_GPIO_MAP_H

#include <Arduino.h>

uint8_t HardwareGpioMap_inputOptionCount();
int8_t HardwareGpioMap_inputOptionAt(uint8_t index);
bool HardwareGpioMap_isAssignableInput(int8_t gpio);
bool HardwareGpioMap_isAnalogInput(int8_t gpio);
bool HardwareGpioMap_isBootStrap(int8_t gpio);

uint8_t HardwareGpioMap_outputOptionCount();
int8_t HardwareGpioMap_outputOptionAt(uint8_t index);
bool HardwareGpioMap_isAssignableOutput(int8_t gpio);

// Board-level provisioning uses a wider set than Channel Map because display, navigation and buses already
// occupy GPIOs that must not appear as ordinary control choices.
bool HardwareGpioMap_isSafePeripheralPin(int8_t gpio);

#endif
