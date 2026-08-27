#include "ChannelValueUtils.h"

#include "Config.h"

namespace {

int32_t roundDivideSigned(int64_t numerator, int64_t denominator) {
    if (numerator >= 0) {
        return (int32_t)((numerator + denominator / 2) / denominator);
    }
    return (int32_t)(-((-numerator + denominator / 2) / denominator));
}

}  // namespace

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
    int32_t result =
        -1000 + ((value - CRSF_CHANNEL_MIN) * 1000L) / span;
    if (result < -1000) result = -1000;
    return (int16_t)result;
}

uint16_t ChannelValueUtils_fromSignedMeter(int32_t signedMeter) {
    if (signedMeter < -1000) signedMeter = -1000;
    if (signedMeter > 1000) signedMeter = 1000;
    if (signedMeter >= 0) {
        return (uint16_t)(
            CRSF_CHANNEL_MID +
            signedMeter * (CRSF_CHANNEL_MAX - CRSF_CHANNEL_MID) / 1000L
        );
    }
    return (uint16_t)(
        CRSF_CHANNEL_MIN +
        (signedMeter + 1000) *
            (CRSF_CHANNEL_MID - CRSF_CHANNEL_MIN) / 1000L
    );
}

uint16_t ChannelValueUtils_applyEndpoints(
    int32_t signedMeter,
    const ChannelConfig &config
) {
    if (signedMeter < -1000) signedMeter = -1000;
    if (signedMeter > 1000) signedMeter = 1000;
    if (signedMeter >= 0) {
        return (uint16_t)(
            config.midOut +
            signedMeter * (config.maxOut - config.midOut) / 1000L
        );
    }
    return (uint16_t)(
        config.minOut +
        (signedMeter + 1000) *
            (config.midOut - config.minOut) / 1000L
    );
}

int16_t ChannelValueUtils_toPositionMeter(uint16_t channelValue) {
    return (int16_t)(ChannelValueUtils_toSignedMeter(channelValue) + 1000);
}

int ChannelValueUtils_toSignedPercent(uint16_t channelValue) {
    return ChannelValueUtils_toSignedMeter(channelValue) / 10;
}

uint8_t ChannelValueUtils_endpointPercent(
    const ChannelConfig &config,
    bool upperLimit
) {
    const int32_t span = upperLimit
        ? CRSF_CHANNEL_MAX - (int32_t)config.midOut
        : (int32_t)config.midOut - CRSF_CHANNEL_MIN;
    const int32_t travel = upperLimit
        ? (int32_t)config.maxOut - config.midOut
        : (int32_t)config.midOut - config.minOut;
    if (span <= 0) return 1;
    int32_t percent = (travel * 100 + span / 2) / span;
    if (percent < 1) percent = 1;
    if (percent > 100) percent = 100;
    return (uint8_t)percent;
}

int32_t ChannelValueUtils_applySignedExpo(
    int32_t value,
    int8_t expoPercent
) {
    if (value < -1000) value = -1000;
    if (value > 1000) value = 1000;

    int32_t expo = expoPercent;
    if (expo < -100) expo = -100;
    if (expo > 100) expo = 100;
    if (expo == 0) return value;

    const int64_t x = value;
    const int64_t linear = x * (100 - expo);
    const int64_t cubicNumerator = x * x * x * expo;
    const int32_t cubic = roundDivideSigned(
        cubicNumerator,
        1000LL * 1000LL
    );
    int32_t result = roundDivideSigned(linear + cubic, 100);
    if (result < -1000) result = -1000;
    if (result > 1000) result = 1000;
    return result;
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
