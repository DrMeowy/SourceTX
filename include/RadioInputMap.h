#ifndef RADIO_INPUT_MAP_H
#define RADIO_INPUT_MAP_H

#include "Types.h"

constexpr int8_t RADIO_INPUT_GPIO_TOUCH = -2;

const char *RadioInputMap_functionName(RadioInputFunction function);
const char *RadioInputMap_sourceName(ChannelSource source);

bool RadioInputMap_isAnalog(RadioInputFunction function);
bool RadioInputMap_isDigital(RadioInputFunction function);
bool RadioInputMap_isSystemAction(RadioInputFunction function);
bool RadioInputMap_usesSecondaryGpio(RadioInputFunction function);
bool RadioInputMap_isSupportedGpio(int8_t gpio);
bool RadioInputMap_isAnalogCapableGpio(int8_t gpio);
bool RadioInputMap_isFunctionSupportedOnGpio(
    int8_t gpio,
    RadioInputFunction function
);

uint8_t RadioInputMap_gpioOptionCount();
int8_t RadioInputMap_gpioOptionAt(uint8_t index);

int8_t RadioInputMap_findFunction(
    const RadioControlSettings &settings,
    RadioInputFunction function
);
int8_t RadioInputMap_sourceToSlot(ChannelSource source);
ChannelSource RadioInputMap_slotToSource(uint8_t slot);

#endif
