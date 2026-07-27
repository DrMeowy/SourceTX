#ifndef THROTTLE_CURVE_UTILS_H
#define THROTTLE_CURVE_UTILS_H

#include <stdint.h>

#include "Types.h"

// Each surface-throttle side stores power at 0, 25, 50, 75, and 100 percent
// physical travel. Direction comes from calibrated trigger orientation.
int8_t ThrottleCurveUtils_clampPowerPoint(int value);
void ThrottleCurveUtils_setLinear(ThrottleCurveSideConfig &curve);
void ThrottleCurveUtils_setLinear(ThrottleCurveConfig &curve);
bool ThrottleCurveUtils_sanitizePower(ThrottleCurveConfig &curve);

// Convert the combined five-point formats used by storage v12/v13 into two
// independent five-point 0..100 travel curves.
void ThrottleCurveUtils_migrateCombinedPower(
    bool enabled,
    const int8_t points[5],
    ThrottleCurveConfig &curve
);
void ThrottleCurveUtils_migrateLegacySigned(
    bool enabled,
    const int8_t points[5],
    ThrottleCurveConfig &curve
);

#endif
