#include "TransportSafetyFrame.h"

#include <stdlib.h>

#include "Config.h"
#include "RadioInputMap.h"

namespace {

int32_t clampValue(int32_t value, int32_t minimum, int32_t maximum) {
    if (value < minimum) return minimum;
    if (value > maximum) return maximum;
    return value;
}

uint16_t safeNeutralFor(
    const ModelConfig &model,
    uint8_t channel
) {
    const ChannelConfig &config = model.channels[channel];
    // Steering/centered accessories include both installation subtrim and the
    // driver's digital trim. Throttle uses its explicit midpoint instead.
    int32_t offset =
        (int32_t)clampValue(config.trim, -100, 100) * 10L +
        (int32_t)clampValue(
            model.digitalTrimPercent[channel], -100, 100
        ) * 10L;
    offset = clampValue(offset, -1000, 1000);
    int32_t output = config.midOut;
    if (offset >= 0) {
        output += ((int32_t)config.maxOut - config.midOut) * offset / 1000L;
    } else {
        output += ((int32_t)config.midOut - config.minOut) * offset / 1000L;
    }
    return (uint16_t)clampValue(
        output,
        CRSF_CHANNEL_MIN,
        CRSF_CHANNEL_MAX
    );
}

uint16_t configuredMidpointFor(const ChannelConfig &config) {
    return (uint16_t)clampValue(
        config.midOut,
        CRSF_CHANNEL_MIN,
        CRSF_CHANNEL_MAX
    );
}

uint16_t safeLowFor(const ChannelConfig &config) {
    // Reversal moves the receiver's OFF position to the upper endpoint.
    const uint16_t output = config.reversed ? config.maxOut : config.minOut;
    return (uint16_t)clampValue(
        output,
        CRSF_CHANNEL_MIN,
        CRSF_CHANNEL_MAX
    );
}

uint16_t safeValueFor(
    const ModelConfig &model,
    uint8_t channel,
    RadioInputFunction function
) {
    switch (function) {
        case RADIO_INPUT_STEERING:
            return safeNeutralFor(model, channel);

        case RADIO_INPUT_THROTTLE:
            // Throttle inhibit is a hard neutral, not a driver-trim command. ESC neutral belongs in the editable
            // midpoint.
            return configuredMidpointFor(model.channels[channel]);

        // Center is the non-commanded three-position state.
        case RADIO_INPUT_SWITCH_3POS_ANALOG:
        case RADIO_INPUT_SWITCH_3POS_DIGITAL:
        case RADIO_INPUT_DRIVE_MODE_3POS_ANALOG:
        case RADIO_INPUT_DRIVE_MODE_3POS_DIGITAL:
            return safeNeutralFor(model, channel);

        // Binary accessories, ARM and generic AUX outputs are forced to their semantic LOW/OFF endpoint. Reversal
        // is honored because some vehicle installations use the upper CRSF endpoint as the physical OFF.
        case RADIO_INPUT_DISABLED:
        case RADIO_INPUT_ANALOG:
        case RADIO_INPUT_SWITCH_2POS:
        case RADIO_INPUT_BUTTON:
        case RADIO_INPUT_THROTTLE_HOLD_BUTTON:
        case RADIO_INPUT_DRIVE_MODE_BUTTON:
        case RADIO_INPUT_BRAKE_ABS_BUTTON:
        case RADIO_INPUT_ARM_SWITCH:
        default:
            return safeLowFor(model.channels[channel]);
    }
}

}  // namespace

void TransportSafetyFrame_build(
    const ModelConfig &model,
    const RadioControlSettings &inputMap,
    uint16_t outChannels[CRSF_CHANNEL_COUNT]
) {
    if (outChannels == nullptr) return;
    for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        const int8_t slot = RadioInputMap_sourceToSlot(
            model.channels[channel].source
        );
        outChannels[channel] = slot >= 0 && slot < RADIO_INPUT_SLOT_COUNT
            ? safeValueFor(
                model,
                channel,
                inputMap.inputs[slot].function
            )
            : CRSF_CHANNEL_MIN;
    }
}

bool TransportSafetyFrame_throttleOutputsAreNeutral(
    const ModelConfig &model,
    const RadioControlSettings &inputMap,
    const uint16_t channels[CRSF_CHANNEL_COUNT],
    uint8_t tolerancePercent,
    uint8_t *maximumOffsetPercent
) {
    if (channels == nullptr) {
        if (maximumOffsetPercent != nullptr) *maximumOffsetPercent = 100;
        return false;
    }
    uint8_t maximum = 0;
    bool safe = true;
    for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        const int8_t slot = RadioInputMap_sourceToSlot(
            model.channels[channel].source
        );
        if (slot < 0 || slot >= RADIO_INPUT_SLOT_COUNT ||
            inputMap.inputs[slot].function != RADIO_INPUT_THROTTLE) continue;

        const ChannelConfig &config = model.channels[channel];
        const int32_t output = channels[channel];
        const int32_t midpoint = config.midOut;
        const int32_t span = output >= midpoint
            ? (int32_t)config.maxOut - midpoint
            : midpoint - (int32_t)config.minOut;
        if (span <= 0) {
            safe = false;
            maximum = 100;
            continue;
        }
        const uint32_t distance = (uint32_t)abs(output - midpoint);
        const uint32_t percent = (distance * 100UL + span / 2) / span;
        const uint8_t bounded = (uint8_t)clampValue(percent, 0, 100);
        if (bounded > maximum) maximum = bounded;
        if (bounded > tolerancePercent) safe = false;
    }
    if (maximumOffsetPercent != nullptr) *maximumOffsetPercent = maximum;
    return safe;
}
