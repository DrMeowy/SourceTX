#ifndef TRANSPORT_SAFETY_FRAME_H
#define TRANSPORT_SAFETY_FRAME_H

#include "Types.h"

// Builds the final frame used whenever CRSF transport is inhibited.
void TransportSafetyFrame_build(
    const ModelConfig &model,
    const RadioControlSettings &inputMap,
    uint16_t outChannels[CRSF_CHANNEL_COUNT]
);

// Checks post-trim throttle offsets relative to configured midpoints.
bool TransportSafetyFrame_throttleOutputsAreNeutral(
    const ModelConfig &model,
    const RadioControlSettings &inputMap,
    const uint16_t channels[CRSF_CHANNEL_COUNT],
    uint8_t tolerancePercent,
    uint8_t *maximumOffsetPercent = nullptr
);

#endif
