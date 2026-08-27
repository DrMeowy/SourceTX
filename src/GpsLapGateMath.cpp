#include "GpsLapGateMath.h"

#include <math.h>

namespace {

constexpr float EARTH_METRES_PER_DEGREE = 111319.49f;
constexpr float DEGREES_TO_RADIANS = 0.01745329251994329577f;

}  // namespace

GpsLapGateProjection GpsLapGate_project(
    int32_t gateLatitudeDegE7,
    int32_t gateLongitudeDegE7,
    uint16_t approachHeadingCentiDeg,
    int32_t latitudeDegE7,
    int32_t longitudeDegE7
) {
    const float gateLatitudeDegrees = gateLatitudeDegE7 / 10000000.0f;
    const float northM =
        (latitudeDegE7 - gateLatitudeDegE7) / 10000000.0f *
        EARTH_METRES_PER_DEGREE;
    const float eastM =
        (longitudeDegE7 - gateLongitudeDegE7) / 10000000.0f *
        EARTH_METRES_PER_DEGREE *
        cosf(gateLatitudeDegrees * DEGREES_TO_RADIANS);
    const float headingRadians =
        approachHeadingCentiDeg / 100.0f * DEGREES_TO_RADIANS;
    const float forwardEast = sinf(headingRadians);
    const float forwardNorth = cosf(headingRadians);

    GpsLapGateProjection result;
    result.alongM = eastM * forwardEast + northM * forwardNorth;
    result.crossM = eastM * forwardNorth - northM * forwardEast;
    result.distanceM = sqrtf(eastM * eastM + northM * northM);
    return result;
}

bool GpsLapGate_crossedForward(
    float previousAlongM,
    const GpsLapGateProjection &current,
    bool approachSideSeen,
    uint16_t speedDeciKph,
    float halfWidthM,
    uint16_t minimumSpeedDeciKph
) {
    return approachSideSeen &&
        previousAlongM < 0.0f && current.alongM >= 0.0f &&
        fabsf(current.crossM) <= halfWidthM &&
        speedDeciKph >= minimumSpeedDeciKph;
}
