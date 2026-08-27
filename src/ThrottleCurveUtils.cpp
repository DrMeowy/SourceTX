#include "ThrottleCurveUtils.h"

#include <Arduino.h>

int8_t ThrottleCurveUtils_clampPowerPoint(int value) {
    return (int8_t)constrain(value, 0, 100);
}

void ThrottleCurveUtils_setLinear(ThrottleCurveSideConfig &curve) {
    static constexpr int8_t LINEAR_POWER[5] = {0, 25, 50, 75, 100};
    for (uint8_t point = 0; point < 5; point++) {
        curve.points[point] = LINEAR_POWER[point];
    }
}

void ThrottleCurveUtils_setLinear(ThrottleCurveConfig &curve) {
    ThrottleCurveUtils_setLinear(curve.forward);
    ThrottleCurveUtils_setLinear(curve.brakeReverse);
}

bool ThrottleCurveUtils_sanitizePower(ThrottleCurveConfig &curve) {
    bool changed = false;
    ThrottleCurveSideConfig *sides[2] = {
        &curve.forward,
        &curve.brakeReverse
    };
    for (ThrottleCurveSideConfig *side : sides) {
        for (uint8_t point = 0; point < 5; point++) {
            const int8_t sanitized =
                ThrottleCurveUtils_clampPowerPoint(side->points[point]);
            if (side->points[point] != sanitized) {
                side->points[point] = sanitized;
                changed = true;
            }
        }
    }
    return changed;
}
