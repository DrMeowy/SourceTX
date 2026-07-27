#ifndef CHANNEL_MANAGER_H
#define CHANNEL_MANAGER_H

#include <Arduino.h>

#include "Types.h"

// ==========================================================
// ChannelManager
//
// Converts raw/smoothed inputs into final CRSF channel values.
// Future RC features go here:
// - endpoints
// - reversing
// - trims
// - expo
// - rates
// - mixes
// - button/switch/pot mapping
// ==========================================================

void ChannelManager_begin();

uint16_t ChannelManager_adcToCrsfCalibrated(
    int value,
    int minVal,
    int centerVal,
    int maxVal,
    uint8_t deadZonePercent
);

// Applies RC-style symmetric cubic expo to a normalized channel
// value. Added in Stage 2 (Basic Settings).
//
// x: normalized value in [-1000, 1000] (ChannelManager's existing
//    internal scale, see normalizeCrsf/denormalizeCrsf in
//    ChannelManager.cpp).
// expoPercent: 0 = linear/unchanged, 100 = maximum center softening.
//   Matches the range and meaning of ChannelConfig::expo. Negative
//   values are clamped to 0 (linear) -- there is no documented
//   "sharpen near center" convention in mainstream RC firmware to
//   replicate, so this does not invent one.
//
// Runs in the CRSF task (core 0), up to CRSF_CHANNEL_COUNT times per
// 4ms frame. Pure integer/fixed-point math, no allocation, no
// floating point, single early-return fast path when expoPercent is
// 0 (the common case for channels that don't use expo).
int32_t ChannelManager_applyExpo(int32_t x, int8_t expoPercent);

uint16_t ChannelManager_applyChannelConfig(
    uint16_t baseValue,
    const ChannelConfig &config
);

void ChannelManager_buildChannels(
    const int inputValues[RADIO_INPUT_SLOT_COUNT],
    const RadioControlSettings &inputMap,
    const ModelConfig &model,
    uint16_t outChannels[CRSF_CHANNEL_COUNT]
);

#endif
