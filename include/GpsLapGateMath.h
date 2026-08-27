#ifndef GPS_LAP_GATE_MATH_H
#define GPS_LAP_GATE_MATH_H

#include <stdint.h>

struct GpsLapGateProjection {
    float alongM = 0.0f;
    float crossM = 0.0f;
    float distanceM = 0.0f;
};

GpsLapGateProjection GpsLapGate_project(
    int32_t gateLatitudeDegE7,
    int32_t gateLongitudeDegE7,
    uint16_t approachHeadingCentiDeg,
    int32_t latitudeDegE7,
    int32_t longitudeDegE7
);

bool GpsLapGate_crossedForward(
    float previousAlongM,
    const GpsLapGateProjection &current,
    bool approachSideSeen,
    uint16_t speedDeciKph,
    float halfWidthM,
    uint16_t minimumSpeedDeciKph
);

#endif
