#ifndef STATUS_INDICATOR_SETTINGS_H
#define STATUS_INDICATOR_SETTINGS_H

#include <Arduino.h>

enum StatusIndicatorMode : uint8_t {
    STATUS_INDICATOR_OFF = 0,
    STATUS_INDICATOR_MONO,
    STATUS_INDICATOR_RGB_PWM,
    STATUS_INDICATOR_RGB_ADDRESSABLE
};

struct StatusIndicatorSettings {
    StatusIndicatorMode mode = STATUS_INDICATOR_OFF;
    int8_t monoPin = -1;
    int8_t redPin = -1;
    int8_t greenPin = -1;
    int8_t bluePin = -1;
    bool activeHigh = true;
    uint8_t brightnessPercent = 60;
};

StatusIndicatorSettings StatusIndicatorSettings_defaults();
void StatusIndicatorSettings_sanitize(StatusIndicatorSettings &settings);
bool StatusIndicatorSettings_load(StatusIndicatorSettings &out);
bool StatusIndicatorSettings_save(const StatusIndicatorSettings &settings);

#endif
