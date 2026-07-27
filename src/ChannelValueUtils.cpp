#include "ChannelValueUtils.h"

#include "Config.h"

int16_t ChannelValueUtils_toSignedMeter(uint16_t channelValue) {
    const int32_t value = channelValue;
    if (value >= CRSF_CHANNEL_MID) {
        const int32_t span = CRSF_CHANNEL_MAX - CRSF_CHANNEL_MID;
        if (span <= 0) return 0;
        int32_t result = ((value - CRSF_CHANNEL_MID) * 1000L) / span;
        if (result > 1000) result = 1000;
        return (int16_t)result;
    }

    const int32_t span = CRSF_CHANNEL_MID - CRSF_CHANNEL_MIN;
    if (span <= 0) return 0;
    int32_t result = -((CRSF_CHANNEL_MID - value) * 1000L) / span;
    if (result < -1000) result = -1000;
    return (int16_t)result;
}

int16_t ChannelValueUtils_toPositionMeter(uint16_t channelValue) {
    return (int16_t)(ChannelValueUtils_toSignedMeter(channelValue) + 1000);
}

int ChannelValueUtils_toSignedPercent(uint16_t channelValue) {
    return ChannelValueUtils_toSignedMeter(channelValue) / 10;
}

int ChannelValueUtils_findFirstSource(
    const ModelConfig &model,
    ChannelSource source
) {
    for (int channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        if (model.channels[channel].source == source) return channel;
    }
    return -1;
}
