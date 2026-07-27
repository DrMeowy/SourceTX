#ifndef ADVANCED_SETTINGS_VIEW_H
#define ADVANCED_SETTINGS_VIEW_H

#include "Types.h"

enum AdvancedValueKind : uint8_t {
    ADV_VALUE_NONE = 0,
    ADV_VALUE_FAILSAFE_MODE,
    ADV_VALUE_FAILSAFE_CHANNEL,
    ADV_VALUE_CURVE_ENABLED,
    ADV_VALUE_CURVE_POINT,
    ADV_VALUE_MIX_ENABLED,
    ADV_VALUE_MIX_SOURCE,
    ADV_VALUE_MIX_CHANNEL,
    ADV_VALUE_MIX_WEIGHT,
    ADV_VALUE_HOLD_ENABLED,
    ADV_VALUE_HOLD_PERCENT,
    ADV_VALUE_STEERING_SPEED_ENABLED,
    ADV_VALUE_STEERING_TURN_SPEED,
    ADV_VALUE_STEERING_RETURN_SPEED,
    ADV_VALUE_ABS_ENABLED,
    ADV_VALUE_ABS_TRIGGER,
    ADV_VALUE_ABS_RELEASE,
    ADV_VALUE_ABS_RATE
};

void AdvancedSettingsView_showFailsafe(const ModelConfig &model, int selected);
void AdvancedSettingsView_showThrottleCurve(
    const ModelConfig &model,
    bool reverseCurve,
    int selected
);
void AdvancedSettingsView_showThrottleHold(
    const ModelConfig &model,
    bool active,
    int selected
);
void AdvancedSettingsView_showSteeringSpeed(
    const ModelConfig &model,
    int selected
);
void AdvancedSettingsView_showBrakeAbs(
    const ModelConfig &model,
    int selected
);
void AdvancedSettingsView_showMixes(const ModelConfig &model, int selected);
void AdvancedSettingsView_showMixEdit(
    const ModelConfig &model,
    uint8_t mixIndex,
    int selected
);
void AdvancedSettingsView_showValue(
    const ModelConfig &model,
    AdvancedValueKind kind,
    uint8_t itemIndex,
    bool reverseCurve
);

#endif
