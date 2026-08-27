#include "AxisCalibration.h"

#include <Arduino.h>

#include "Config.h"

uint16_t AxisCalibration_toCrsf(
    int value,
    int minimum,
    int center,
    int maximum,
    uint8_t deadZonePercent
) {
    if (!(minimum < center && center < maximum)) return CRSF_CHANNEL_MID;

    value = constrain(value, minimum, maximum);
    deadZonePercent = constrain(deadZonePercent, 0, 20);

    const int lowSpan = center - minimum;
    const int highSpan = maximum - center;
    const int lowDead = (lowSpan * deadZonePercent) / 100;
    const int highDead = (highSpan * deadZonePercent) / 100;
    const int lowEdge = center - lowDead;
    const int highEdge = center + highDead;

    if (value >= lowEdge && value <= highEdge) return CRSF_CHANNEL_MID;

    if (value > highEdge) {
        if (highEdge >= maximum) return CRSF_CHANNEL_MID;
        return constrain(
            map(value, highEdge, maximum, CRSF_CHANNEL_MID, CRSF_CHANNEL_MAX),
            CRSF_CHANNEL_MID,
            CRSF_CHANNEL_MAX
        );
    }

    if (lowEdge <= minimum) return CRSF_CHANNEL_MID;
    return constrain(
        map(value, minimum, lowEdge, CRSF_CHANNEL_MIN, CRSF_CHANNEL_MID),
        CRSF_CHANNEL_MIN,
        CRSF_CHANNEL_MID
    );
}

uint16_t AxisCalibration_applyDirection(uint16_t value, bool inverted) {
    if (!inverted) return value;
    if (value >= CRSF_CHANNEL_MID) {
        return (uint16_t)map(
            value,
            CRSF_CHANNEL_MID,
            CRSF_CHANNEL_MAX,
            CRSF_CHANNEL_MID,
            CRSF_CHANNEL_MIN
        );
    }
    return (uint16_t)map(
        value,
        CRSF_CHANNEL_MIN,
        CRSF_CHANNEL_MID,
        CRSF_CHANNEL_MAX,
        CRSF_CHANNEL_MID
    );
}
