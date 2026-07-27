#ifndef CHANNEL_VALUE_UTILS_H
#define CHANNEL_VALUE_UTILS_H

#include <stdint.h>

#include "Types.h"

int16_t ChannelValueUtils_toSignedMeter(uint16_t channelValue);
// Dashboard-style channel position: minimum=0, center=1000, maximum=2000.
int16_t ChannelValueUtils_toPositionMeter(uint16_t channelValue);
int ChannelValueUtils_toSignedPercent(uint16_t channelValue);
int ChannelValueUtils_findFirstSource(
    const ModelConfig &model,
    ChannelSource source
);

#endif
