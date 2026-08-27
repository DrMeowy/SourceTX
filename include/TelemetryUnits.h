#ifndef TELEMETRY_UNITS_H
#define TELEMETRY_UNITS_H

#include <stddef.h>
#include <stdint.h>

#include "Types.h"

namespace TelemetryUnits {

bool imperial();
float speed(uint16_t deciKph);
const char *speedUnit();
float altitude(int32_t meters);
const char *altitudeUnit();
float verticalSpeed(int16_t centimetersPerSecond);
const char *verticalSpeedUnit();
void formatDistance(uint32_t meters, char *out, size_t outSize);
void formatTemperature(int16_t deciC, char *out, size_t outSize);

}  // namespace TelemetryUnits

#endif
