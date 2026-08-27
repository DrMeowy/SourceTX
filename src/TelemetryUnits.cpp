#include "TelemetryUnits.h"

#include <stdio.h>

#include "BatterySafety.h"

namespace TelemetryUnits {

bool imperial() {
    return BatterySafety_settings().unitSystem == UNIT_SYSTEM_IMPERIAL;
}

float speed(uint16_t deciKph) {
    const float kph = deciKph / 10.0f;
    return imperial() ? kph * 0.621371f : kph;
}

const char *speedUnit() { return imperial() ? "mph" : "km/h"; }

float altitude(int32_t meters) {
    return imperial() ? meters * 3.28084f : (float)meters;
}

const char *altitudeUnit() { return imperial() ? "ft" : "m"; }

float verticalSpeed(int16_t centimetersPerSecond) {
    const float metersPerSecond = centimetersPerSecond / 100.0f;
    return imperial() ? metersPerSecond * 3.28084f : metersPerSecond;
}

const char *verticalSpeedUnit() { return imperial() ? "ft/s" : "m/s"; }

void formatDistance(uint32_t meters, char *out, size_t outSize) {
    if (out == nullptr || outSize == 0) return;
    if (imperial()) {
        const float feet = meters * 3.28084f;
        if (feet >= 5280.0f) {
            snprintf(out, outSize, "%.2f mi", feet / 5280.0f);
        } else {
            snprintf(out, outSize, "%.0f ft", feet);
        }
    } else if (meters >= 10000U) {
        snprintf(out, outSize, "%.2f km", meters / 1000.0f);
    } else {
        snprintf(out, outSize, "%lu m", (unsigned long)meters);
    }
}

void formatTemperature(int16_t deciC, char *out, size_t outSize) {
    if (out == nullptr || outSize == 0) return;
    if (imperial()) {
        snprintf(out, outSize, "%.1f F", deciC * 0.18f + 32.0f);
    } else {
        snprintf(out, outSize, "%.1f C", deciC / 10.0f);
    }
}

}  // namespace TelemetryUnits
