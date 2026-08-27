#ifndef CHANNEL_MANAGER_H
#define CHANNEL_MANAGER_H

#include <Arduino.h>

#include "Types.h"

// Converts calibrated inputs and model settings into CRSF channel values.

void ChannelManager_begin();

uint16_t ChannelManager_adcToCrsfCalibrated(
    int value,
    int minVal,
    int centerVal,
    int maxVal,
    uint8_t deadZonePercent
);

// Applies reversal, expo, rate, trim, and configured output endpoints.
uint16_t ChannelManager_applyChannelConfig(
    uint16_t baseValue,
    const ChannelConfig &config
);

uint16_t ChannelManager_applyChannelConfigProfessional(
    uint16_t baseValue,
    const ChannelConfig &config,
    const DirectionalChannelResponse &response,
    int8_t digitalTrimPercent
);

void ChannelManager_buildChannels(
    const int inputValues[RADIO_INPUT_SLOT_COUNT],
    const RadioControlSettings &inputMap,
    const ModelConfig &model,
    uint16_t outChannels[CRSF_CHANNEL_COUNT]
);

#endif
