#ifndef ADVANCED_SETTINGS_VIEW_H
#define ADVANCED_SETTINGS_VIEW_H

#include "Types.h"

static constexpr int UI_ADV_DROPDOWN_HOLD_CONTROL_BASE = 6000;
static constexpr int UI_ADV_DROPDOWN_ABS_CONTROL_BASE = 6100;
static constexpr int UI_ADV_DROPDOWN_MIX_SOURCE_BASE = 6200;
static constexpr int UI_ADV_DROPDOWN_MIX_TARGET_BASE = 6300;
static constexpr int UI_ADV_DROPDOWN_MIX_CONDITION_BASE = 6400;
static constexpr int UI_ADV_DROPDOWN_MIX_MODE_BASE = 6450;
static constexpr int UI_ADV_DROPDOWN_MIX_CONDITION_POLARITY_BASE = 6480;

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
    ADV_VALUE_MIX_NEGATIVE_WEIGHT,
    ADV_VALUE_MIX_POSITIVE_WEIGHT,
    ADV_VALUE_MIX_CONDITION,
    ADV_VALUE_HOLD_ENABLED,
    ADV_VALUE_HOLD_CONTROL,
    ADV_VALUE_HOLD_PERCENT,
    ADV_VALUE_STEERING_SPEED_ENABLED,
    ADV_VALUE_STEERING_TURN_SPEED,
    ADV_VALUE_STEERING_RETURN_SPEED,
    ADV_VALUE_ABS_ENABLED,
    ADV_VALUE_ABS_CONTROL,
    ADV_VALUE_ABS_TRIGGER,
    ADV_VALUE_ABS_RELEASE,
    ADV_VALUE_ABS_RATE,
    ADV_VALUE_ABS_DELAY,
    ADV_VALUE_ABS_DUTY,
    ADV_VALUE_ABS_STEERING_MIX,
    ADV_VALUE_MIX_OFFSET,
    ADV_VALUE_MIX_SPEED
};

void AdvancedSettingsView_showFailsafe(const ModelConfig &model, int selected);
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
void AdvancedSettingsView_showMixTabbed(
    const ModelConfig &model,
    uint8_t mixIndex,
    int selected
);
bool AdvancedSettingsView_openInlineDropdown(int row, bool tabbed);
void AdvancedSettingsView_showValue(
    const ModelConfig &model,
    AdvancedValueKind kind,
    uint8_t itemIndex,
    bool reverseCurve
);

#endif
