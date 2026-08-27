#ifndef CHANNEL_VALUE_UTILS_H
#define CHANNEL_VALUE_UTILS_H

#include <stdint.h>

#include "Types.h"

int16_t ChannelValueUtils_toSignedMeter(uint16_t channelValue);
uint16_t ChannelValueUtils_fromSignedMeter(int32_t signedMeter);
uint16_t ChannelValueUtils_applyEndpoints(
    int32_t signedMeter,
    const ChannelConfig &config
);
// Dashboard-style channel position: minimum=0, center=1000, maximum=2000.
int16_t ChannelValueUtils_toPositionMeter(uint16_t channelValue);
int ChannelValueUtils_toSignedPercent(uint16_t channelValue);
// Convert one stored CRSF endpoint span into the normalized travel percentage
// shown by ordinary transmitter UI. This is presentation-only.
uint8_t ChannelValueUtils_endpointPercent(
    const ChannelConfig &config,
    bool upperLimit
);
// Symmetric cubic expo on the normalized -1000..1000 channel range.
int32_t ChannelValueUtils_applySignedExpo(
    int32_t value,
    int8_t expoPercent
);
int ChannelValueUtils_findFirstSource(
    const ModelConfig &model,
    ChannelSource source
);

#endif
