#include "AdvancedSettingsView.h"

#include <stdio.h>

#include "UiManager.h"

namespace {

const char *failsafeModeName(FailsafeMode mode) {
    if (mode == FAILSAFE_NEUTRAL) return "NEUTRAL";
    if (mode == FAILSAFE_CUSTOM) return "CUSTOM";
    return "HOLD";
}

const char *mixSourceName(ModelMixSource source) {
    return source == MODEL_MIX_THROTTLE ? "THROTTLE" : "STEERING";
}

const UiValueEditorActions VALUE_ACTIONS = {"-", "", "+"};

}  // namespace

void AdvancedSettingsView_showFailsafe(const ModelConfig &model, int selected) {
    static char labels[CRSF_CHANNEL_COUNT + 2][38];
    static const char *items[CRSF_CHANNEL_COUNT + 2];
    int count = 0;

    snprintf(
        labels[count], sizeof(labels[count]),
        "MODE  %s", failsafeModeName(model.failsafe.mode)
    );
    items[count] = labels[count];
    count++;
    if (model.failsafe.mode == FAILSAFE_CUSTOM) {
        for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
            snprintf(
                labels[count], sizeof(labels[count]),
                "CH%02u  %+d%%", channel + 1,
                model.failsafe.channelPercent[channel]
            );
            items[count] = labels[count];
            count++;
        }
    }
    snprintf(labels[count], sizeof(labels[count]), "SYNC TO RECEIVER  >");
    items[count] = labels[count];
    count++;
    UiManager_showMenuList(
        "FAILSAFE PROFILE",
        "MODEL / LOCAL",
        items,
        count,
        selected,
        "RECEIVER SYNC REQUIRES DISCOVERED PARAMETERS"
    );
}

void AdvancedSettingsView_showThrottleCurve(
    const ModelConfig &model,
    bool reverseCurve,
    int selected
) {
    UiManager_showThrottleCurve(model.throttleCurve, reverseCurve, selected);
}

void AdvancedSettingsView_showThrottleHold(
    const ModelConfig &model,
    bool active,
    int selected
) {
    static char labels[3][38];
    static const char *items[3];
    snprintf(labels[0], sizeof(labels[0]), "BUTTON  %s",
        model.throttleHold.enabled ? "ENABLED" : "DISABLED");
    snprintf(labels[1], sizeof(labels[1]), "HOLD OUTPUT  %+d%%",
        model.throttleHold.holdPercent);
    snprintf(labels[2], sizeof(labels[2]), "ACTIVE NOW  %s",
        active ? "YES" : "NO");
    for (int i = 0; i < 3; i++) items[i] = labels[i];
    UiManager_showMenuList(
        "THROTTLE HOLD",
        active ? "OUTPUT OVERRIDDEN" : "MODEL SAFETY",
        items, 3, selected,
        "SHORT ACTION BUTTON TOGGLE"
    );
}

void AdvancedSettingsView_showSteeringSpeed(
    const ModelConfig &model,
    int selected
) {
    static char labels[3][40];
    static const char *items[3];
    snprintf(
        labels[0], sizeof(labels[0]),
        "STEERING SPEED  %s",
        model.steeringSpeed.enabled ? "ON" : "OFF"
    );
    snprintf(
        labels[1], sizeof(labels[1]),
        "TURN SPEED  %u%%",
        model.steeringSpeed.turnPercent
    );
    snprintf(
        labels[2], sizeof(labels[2]),
        "RETURN SPEED  %u%%",
        model.steeringSpeed.returnPercent
    );
    for (int i = 0; i < 3; i++) items[i] = labels[i];
    UiManager_showMenuList(
        "STEERING SPEED",
        model.steeringSpeed.enabled ? "RATE LIMITED" : "DIRECT",
        items, 3, selected,
        "100% DIRECT  /  LOWER SLOWER"
    );
}

void AdvancedSettingsView_showBrakeAbs(
    const ModelConfig &model,
    int selected
) {
    static char labels[4][40];
    static const char *items[4];
    snprintf(labels[0], sizeof(labels[0]), "BRAKE ABS  %s",
        model.brakeAbs.enabled ? "ON" : "OFF");
    snprintf(labels[1], sizeof(labels[1]), "TRIGGER  %u%%",
        model.brakeAbs.triggerPercent);
    snprintf(labels[2], sizeof(labels[2]), "RELEASE  %u%%",
        model.brakeAbs.releasePercent);
    snprintf(labels[3], sizeof(labels[3]), "PULSE RATE  %u Hz",
        model.brakeAbs.pulseRateHz);
    for (int index = 0; index < 4; index++) items[index] = labels[index];
    UiManager_showMenuList(
        "BRAKE ABS",
        model.brakeAbs.enabled ? "BRAKE PULSING ACTIVE" : "DIRECT BRAKE",
        items,
        4,
        selected,
        "BRAKE SIDE ONLY  /  MODEL SETTING"
    );
}

void AdvancedSettingsView_showMixes(const ModelConfig &model, int selected) {
    static char labels[MODEL_MIX_COUNT][44];
    static const char *items[MODEL_MIX_COUNT];
    for (uint8_t index = 0; index < MODEL_MIX_COUNT; index++) {
        const ModelMixConfig &mix = model.mixes[index];
        if (mix.enabled) {
            snprintf(
                labels[index], sizeof(labels[index]),
                "M%u %s > CH%02u  %+d%%",
                index + 1, mixSourceName(mix.source),
                mix.destinationChannel + 1, mix.weightPercent
            );
        } else {
            snprintf(labels[index], sizeof(labels[index]), "M%u  OFF", index + 1);
        }
        items[index] = labels[index];
    }
    UiManager_showMenuList(
        "MODEL MIXES", "4 FIXED SLOTS",
        items, MODEL_MIX_COUNT, selected,
        "ADDITIVE / PRE-ENDPOINT"
    );
}

void AdvancedSettingsView_showMixEdit(
    const ModelConfig &model,
    uint8_t mixIndex,
    int selected
) {
    static char labels[4][36];
    static const char *items[4];
    const ModelMixConfig &mix = model.mixes[mixIndex];
    snprintf(labels[0], sizeof(labels[0]), "ENABLED  %s", mix.enabled ? "YES" : "NO");
    snprintf(labels[1], sizeof(labels[1]), "SOURCE  %s", mixSourceName(mix.source));
    snprintf(labels[2], sizeof(labels[2]), "TARGET  CH%02u", mix.destinationChannel + 1);
    snprintf(labels[3], sizeof(labels[3]), "WEIGHT  %+d%%", mix.weightPercent);
    for (int i = 0; i < 4; i++) items[i] = labels[i];

    char subtitle[16];
    snprintf(subtitle, sizeof(subtitle), "MIX %u", mixIndex + 1);
    UiManager_showMenuList(
        "EDIT MIX", subtitle, items, 4, selected,
        "PER MODEL / APPLIES WHEN YOU EXIT"
    );
}

void AdvancedSettingsView_showValue(
    const ModelConfig &model,
    AdvancedValueKind kind,
    uint8_t itemIndex,
    bool reverseCurve
) {
    char label[28];
    char value[28];
    int meter = 0;
    const char *context = "MODEL";

    switch (kind) {
        case ADV_VALUE_FAILSAFE_MODE:
            snprintf(label, sizeof(label), "FAILSAFE MODE");
            snprintf(value, sizeof(value), "%s", failsafeModeName(model.failsafe.mode));
            break;
        case ADV_VALUE_FAILSAFE_CHANNEL:
            snprintf(label, sizeof(label), "CH%02u POSITION", itemIndex + 1);
            snprintf(value, sizeof(value), "%+d%%", model.failsafe.channelPercent[itemIndex]);
            meter = model.failsafe.channelPercent[itemIndex];
            break;
        case ADV_VALUE_CURVE_ENABLED:
            snprintf(
                label,
                sizeof(label),
                "%s CURVE",
                reverseCurve ? "BRAKE / REVERSE" : "THROTTLE"
            );
            snprintf(
                value,
                sizeof(value),
                "%s",
                (reverseCurve
                    ? model.throttleCurve.brakeReverse.enabled
                    : model.throttleCurve.forward.enabled) ? "ON" : "OFF"
            );
            break;
        case ADV_VALUE_CURVE_POINT: {
            const int inputs[5] = {0, 25, 50, 75, 100};
            const ThrottleCurveSideConfig &curve = reverseCurve
                ? model.throttleCurve.brakeReverse
                : model.throttleCurve.forward;
            snprintf(label, sizeof(label), "TRAVEL %d%%", inputs[itemIndex]);
            snprintf(
                value,
                sizeof(value),
                "%d%% POWER",
                curve.points[itemIndex]
            );
            meter = curve.points[itemIndex];
            break;
        }
        case ADV_VALUE_MIX_ENABLED:
            snprintf(label, sizeof(label), "MIX ENABLED");
            snprintf(value, sizeof(value), "%s", model.mixes[itemIndex].enabled ? "YES" : "NO");
            break;
        case ADV_VALUE_MIX_SOURCE:
            snprintf(label, sizeof(label), "MIX SOURCE");
            snprintf(value, sizeof(value), "%s", mixSourceName(model.mixes[itemIndex].source));
            break;
        case ADV_VALUE_MIX_CHANNEL:
            snprintf(label, sizeof(label), "DESTINATION");
            snprintf(value, sizeof(value), "CH%02u", model.mixes[itemIndex].destinationChannel + 1);
            break;
        case ADV_VALUE_MIX_WEIGHT:
            snprintf(label, sizeof(label), "MIX WEIGHT");
            snprintf(value, sizeof(value), "%+d%%", model.mixes[itemIndex].weightPercent);
            meter = model.mixes[itemIndex].weightPercent;
            break;
        case ADV_VALUE_HOLD_ENABLED:
            snprintf(label, sizeof(label), "ACTION BUTTON");
            snprintf(value, sizeof(value), "%s",
                model.throttleHold.enabled ? "ENABLED" : "DISABLED");
            break;
        case ADV_VALUE_HOLD_PERCENT:
            snprintf(label, sizeof(label), "HOLD OUTPUT");
            snprintf(value, sizeof(value), "%+d%%",
                model.throttleHold.holdPercent);
            meter = model.throttleHold.holdPercent;
            break;
        case ADV_VALUE_STEERING_SPEED_ENABLED:
            snprintf(label, sizeof(label), "STEERING SPEED");
            snprintf(value, sizeof(value), "%s",
                model.steeringSpeed.enabled ? "ON" : "OFF");
            break;
        case ADV_VALUE_STEERING_TURN_SPEED:
            snprintf(label, sizeof(label), "TURN SPEED");
            snprintf(value, sizeof(value), "%u%%",
                model.steeringSpeed.turnPercent);
            meter = model.steeringSpeed.turnPercent;
            break;
        case ADV_VALUE_STEERING_RETURN_SPEED:
            snprintf(label, sizeof(label), "RETURN SPEED");
            snprintf(value, sizeof(value), "%u%%",
                model.steeringSpeed.returnPercent);
            meter = model.steeringSpeed.returnPercent;
            break;
        case ADV_VALUE_ABS_ENABLED:
            snprintf(label, sizeof(label), "BRAKE ABS");
            snprintf(value, sizeof(value), "%s",
                model.brakeAbs.enabled ? "ON" : "OFF");
            break;
        case ADV_VALUE_ABS_TRIGGER:
            snprintf(label, sizeof(label), "BRAKE TRIGGER");
            snprintf(value, sizeof(value), "%u%%",
                model.brakeAbs.triggerPercent);
            meter = model.brakeAbs.triggerPercent;
            break;
        case ADV_VALUE_ABS_RELEASE:
            snprintf(label, sizeof(label), "PULSE RELEASE");
            snprintf(value, sizeof(value), "%u%%",
                model.brakeAbs.releasePercent);
            meter = model.brakeAbs.releasePercent;
            break;
        case ADV_VALUE_ABS_RATE:
            snprintf(label, sizeof(label), "PULSE RATE");
            snprintf(value, sizeof(value), "%u Hz",
                model.brakeAbs.pulseRateHz);
            meter = model.brakeAbs.pulseRateHz * 5;
            break;
        default:
            snprintf(label, sizeof(label), "VALUE");
            snprintf(value, sizeof(value), "---");
            break;
    }

    UiValueEditorField field = {label, value, meter, meter != 0};
    UiManager_showValueEditor(
        "ADVANCED SETUP", context,
        &field, 1, 0, VALUE_ACTIONS
    );
}
