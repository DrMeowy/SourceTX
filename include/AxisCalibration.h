#ifndef AXIS_CALIBRATION_H
#define AXIS_CALIBRATION_H

#include <stdint.h>

uint16_t AxisCalibration_toCrsf(
    int value,
    int minimum,
    int center,
    int maximum,
    uint8_t deadZonePercent
);

uint16_t AxisCalibration_applyDirection(uint16_t value, bool inverted);

#endif
