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

namespace {

int8_t midpoint(int a, int b) {
    return ThrottleCurveUtils_clampPowerPoint((a + b) / 2);
}

}  // namespace

void ThrottleCurveUtils_migrateCombinedPower(
    bool enabled,
    const int8_t points[5],
    ThrottleCurveConfig &curve
) {
    curve.forward.enabled = enabled;
    curve.brakeReverse.enabled = enabled;

    const int neutral = 0;
    const int reverse50 = constrain((int)points[1], 0, 100);
    const int reverse100 = constrain((int)points[0], 0, 100);
    const int forward50 = constrain((int)points[3], 0, 100);
    const int forward100 = constrain((int)points[4], 0, 100);
    curve.brakeReverse.points[0] = neutral;
    curve.brakeReverse.points[1] = midpoint(neutral, reverse50);
    curve.brakeReverse.points[2] = reverse50;
    curve.brakeReverse.points[3] = midpoint(reverse50, reverse100);
    curve.brakeReverse.points[4] = reverse100;
    curve.forward.points[0] = neutral;
    curve.forward.points[1] = midpoint(neutral, forward50);
    curve.forward.points[2] = forward50;
    curve.forward.points[3] = midpoint(forward50, forward100);
    curve.forward.points[4] = forward100;
}

void ThrottleCurveUtils_migrateLegacySigned(
    bool enabled,
    const int8_t points[5],
    ThrottleCurveConfig &curve
) {
    int8_t magnitude[5];
    for (uint8_t point = 0; point < 5; point++) {
        const int legacy = constrain((int)points[point], -100, 100);
        magnitude[point] = (int8_t)(legacy < 0 ? -legacy : legacy);
    }
    magnitude[2] = 0;
    ThrottleCurveUtils_migrateCombinedPower(enabled, magnitude, curve);
}
