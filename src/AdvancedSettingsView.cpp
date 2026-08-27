#include "AdvancedSettingsView.h"

#include <stdio.h>

#include "ControlAssignment.h"
#include "UiManager.h"
#include "UiMenuView.h"
#include "UiTabbedMenuView.h"

namespace {

const char *failsafeModeName(FailsafeMode mode) {
    if (mode == FAILSAFE_NEUTRAL) return "NEUTRAL";
    if (mode == FAILSAFE_CUSTOM) return "CUSTOM";
    return "HOLD";
}

const char *mixSourceName(ModelMixSource source) {
    if (source == MODEL_MIX_STEERING) return "STEERING";
    if (source == MODEL_MIX_THROTTLE) return "THROTTLE";
    static char channelName[8];
    const int channel = (int)source - (int)MODEL_MIX_CHANNEL_1;
    if (channel >= 0 && channel < CRSF_CHANNEL_COUNT) {
        snprintf(channelName, sizeof(channelName), "CH%02d", channel + 1);
        return channelName;
    }
    return "STEERING";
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

void AdvancedSettingsView_showThrottleHold(
    const ModelConfig &model,
    bool active,
    int selected
) {
    static char labels[4][42];
    static const char *items[4];
    char assignment[28];
    ControlAssignment_format(
        model, model.throttleHoldControlSlot,
        assignment, sizeof(assignment)
    );
    snprintf(labels[0], sizeof(labels[0]), "THROTTLE HOLD  %s",
        model.throttleHold.enabled ? "ENABLED" : "DISABLED");
    snprintf(labels[1], sizeof(labels[1]), "CONTROL  %s", assignment);
    snprintf(labels[2], sizeof(labels[2]), "HOLD OUTPUT  %+d%%",
        model.throttleHold.holdPercent);
    snprintf(labels[3], sizeof(labels[3]), "ACTIVE NOW  %s",
        active ? "YES" : "NO");
    for (int i = 0; i < 4; i++) items[i] = labels[i];
    static char controlOptions[512];
    int selectedControl = 0;
    ControlAssignment_buildOptions(
        model,
        CONTROL_ASSIGN_THROTTLE_HOLD,
        model.throttleHoldControlSlot,
        controlOptions,
        sizeof(controlOptions),
        &selectedControl);
    const UiInlineDropdownSpec dropdown = {
        1, controlOptions, selectedControl,
        UI_ADV_DROPDOWN_HOLD_CONTROL_BASE, 250};
    UiManager_showMenuListWithDropdowns(
        "THROTTLE HOLD",
        active ? "OUTPUT OVERRIDDEN" : "MODEL SAFETY",
        items, 4, selected,
        "CONTROL USES AN EXISTING MAPPED BUTTON / SWITCH",
        &dropdown,
        1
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
    const uint32_t turnMs = 20UL +
        (100UL - model.steeringSpeed.turnPercent) * 10UL;
    const uint32_t returnMs = 20UL +
        (100UL - model.steeringSpeed.returnPercent) * 10UL;
    snprintf(labels[1], sizeof(labels[1]), "TURN  %u%%  ~%lums",
        model.steeringSpeed.turnPercent, (unsigned long)turnMs);
    snprintf(
        labels[2], sizeof(labels[2]),
        "RETURN  %u%%  ~%lums",
        model.steeringSpeed.returnPercent, (unsigned long)returnMs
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
    static char labels[8][42];
    static const char *items[8];
    char assignment[28];
    ControlAssignment_format(
        model, model.brakeAbsControlSlot,
        assignment, sizeof(assignment)
    );
    snprintf(labels[0], sizeof(labels[0]), "BRAKE ABS  %s",
        model.brakeAbs.enabled ? "ON" : "OFF");
    snprintf(labels[1], sizeof(labels[1]), "CONTROL  %s", assignment);
    snprintf(labels[2], sizeof(labels[2]), "TRIGGER  %u%%",
        model.brakeAbs.triggerPercent);
    snprintf(labels[3], sizeof(labels[3]), "RELEASE  %u%%",
        model.brakeAbs.releasePercent);
    snprintf(labels[4], sizeof(labels[4]), "PULSE RATE  %u Hz",
        model.brakeAbs.pulseRateHz);
    snprintf(labels[5], sizeof(labels[5]), "START DELAY  %ums",
        model.brakeAbsProfessional.delayMs);
    snprintf(labels[6], sizeof(labels[6]), "BRAKE DUTY  %u%%",
        model.brakeAbsProfessional.dutyPercent);
    snprintf(labels[7], sizeof(labels[7]), "STEERING MIX  %u%%",
        model.brakeAbsProfessional.steeringMixPercent);
    for (int index = 0; index < 8; index++) items[index] = labels[index];
    static char controlOptions[512];
    int selectedControl = 0;
    ControlAssignment_buildOptions(
        model,
        CONTROL_ASSIGN_BRAKE_ABS,
        model.brakeAbsControlSlot,
        controlOptions,
        sizeof(controlOptions),
        &selectedControl);
    const UiInlineDropdownSpec dropdown = {
        1, controlOptions, selectedControl,
        UI_ADV_DROPDOWN_ABS_CONTROL_BASE, 250};
    UiManager_showMenuListWithDropdowns(
        "BRAKE ABS",
        model.brakeAbs.enabled ? "BRAKE PULSING ACTIVE" : "DIRECT BRAKE",
        items,
        8,
        selected,
        "DELAY, DUTY AND STEERING MIX APPLY ON BRAKE SIDE",
        &dropdown,
        1
    );
}

void AdvancedSettingsView_showMixTabbed(
    const ModelConfig &model,
    uint8_t mixIndex,
    int selected
) {
    static const char *tabs[MODEL_MIX_COUNT] = {"M1", "M2", "M3", "M4"};
    static char labels[10][44];
    static const char *items[10];
    const ModelMixConfig &mix = model.mixes[mixIndex];
    const ModelMixAdvancedConfig &advanced = model.mixAdvanced[mixIndex];
    snprintf(labels[0], sizeof(labels[0]), "ENABLED  %s",
        mix.enabled ? "YES" : "NO");
    snprintf(labels[1], sizeof(labels[1]), "SOURCE  %s",
        mixSourceName(mix.source));
    snprintf(labels[2], sizeof(labels[2]), "TARGET  CH%02u",
        mix.destinationChannel + 1);
    snprintf(labels[3], sizeof(labels[3]), "%s RATE  %+d%%",
        mix.source == MODEL_MIX_THROTTLE ? "BRAKE / REV" : "LEFT",
        advanced.negativeWeightPercent);
    snprintf(labels[4], sizeof(labels[4]), "%s RATE  %+d%%",
        mix.source == MODEL_MIX_THROTTLE ? "FORWARD" : "RIGHT",
        advanced.positiveWeightPercent);
    snprintf(labels[5], sizeof(labels[5]), "OFFSET  %+d%%",
        model.mixProfessional[mixIndex].offsetPercent);
    snprintf(labels[6], sizeof(labels[6]), "MODE  %s",
        model.mixProfessional[mixIndex].mode == MODEL_MIX_REPLACE
            ? "REPLACE" : "ADD");
    snprintf(labels[7], sizeof(labels[7]), "SPEED  %u%%",
        model.mixProfessional[mixIndex].speedPercent);
    if (advanced.conditionInputSlot < 0) {
        snprintf(labels[8], sizeof(labels[8]), "CONDITION  ALWAYS");
    } else {
        snprintf(labels[8], sizeof(labels[8]), "CONDITION  INPUT %u",
            advanced.conditionInputSlot + 1);
    }
    snprintf(labels[9], sizeof(labels[9]), "ACTIVE LEVEL  %s",
        model.mixProfessional[mixIndex].conditionInverted ? "LOW" : "HIGH");
    for (int row = 0; row < 10; row++) items[row] = labels[row];
    static char targetOptions[96];
    if (targetOptions[0] == '\0') {
        size_t used = 0;
        for (int channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
            const int written = snprintf(
                targetOptions + used,
                sizeof(targetOptions) - used,
                "%sCH%02d",
                channel == 0 ? "" : "\n",
                channel + 1);
            if (written < 0 ||
                (size_t)written >= sizeof(targetOptions) - used) break;
            used += (size_t)written;
        }
    }
    static char conditionOptions[512];
    int conditionSelection = 0;
    ControlAssignment_buildOptions(
        model,
        CONTROL_ASSIGN_MIX_CONDITION,
        advanced.conditionInputSlot,
        conditionOptions,
        sizeof(conditionOptions),
        &conditionSelection);
    static char sourceOptions[160];
    if (sourceOptions[0] == '\0') {
        size_t used = (size_t)snprintf(
            sourceOptions, sizeof(sourceOptions), "STEERING\nTHROTTLE");
        for (int channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
            const int written = snprintf(
                sourceOptions + used, sizeof(sourceOptions) - used,
                "\nCH%02d", channel + 1);
            if (written < 0 ||
                (size_t)written >= sizeof(sourceOptions) - used) break;
            used += (size_t)written;
        }
    }
    const UiInlineDropdownSpec dropdowns[5] = {
        {1, sourceOptions, (int)mix.source,
            UI_ADV_DROPDOWN_MIX_SOURCE_BASE, 170},
        {2, targetOptions, mix.destinationChannel,
            UI_ADV_DROPDOWN_MIX_TARGET_BASE, 138},
        {6, "ADD\nREPLACE", model.mixProfessional[mixIndex].mode,
            UI_ADV_DROPDOWN_MIX_MODE_BASE, 150},
        {8, conditionOptions, conditionSelection,
            UI_ADV_DROPDOWN_MIX_CONDITION_BASE, 250},
        {9, "HIGH\nLOW", model.mixProfessional[mixIndex].conditionInverted,
            UI_ADV_DROPDOWN_MIX_CONDITION_POLARITY_BASE, 140}
    };
    UiManager_showTabbedMenuWithDropdowns(
        "MODEL MIXES",
        tabs,
        MODEL_MIX_COUNT,
        mixIndex,
        -1,
        items,
        10,
        selected,
        "ANY CHANNEL SOURCE / ADD OR REPLACE / SLEW LIMIT",
        dropdowns,
        5
    );
}

bool AdvancedSettingsView_openInlineDropdown(int row, bool tabbed) {
    return tabbed
        ? UiTabbedMenuView_openDropdownForItem(row)
        : UiMenuView_openDropdownForItem(row);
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
        case ADV_VALUE_MIX_NEGATIVE_WEIGHT:
            snprintf(label, sizeof(label), "%s RATE",
                model.mixes[itemIndex].source == MODEL_MIX_THROTTLE
                    ? "BRAKE / REVERSE" : "LEFT");
            snprintf(value, sizeof(value), "%+d%%",
                model.mixAdvanced[itemIndex].negativeWeightPercent);
            meter = model.mixAdvanced[itemIndex].negativeWeightPercent;
            break;
        case ADV_VALUE_MIX_POSITIVE_WEIGHT:
            snprintf(label, sizeof(label), "%s RATE",
                model.mixes[itemIndex].source == MODEL_MIX_THROTTLE
                    ? "FORWARD" : "RIGHT");
            snprintf(value, sizeof(value), "%+d%%",
                model.mixAdvanced[itemIndex].positiveWeightPercent);
            meter = model.mixAdvanced[itemIndex].positiveWeightPercent;
            break;
        case ADV_VALUE_MIX_CONDITION:
            snprintf(label, sizeof(label), "ACTIVE CONDITION");
            if (model.mixAdvanced[itemIndex].conditionInputSlot < 0) {
                snprintf(value, sizeof(value), "ALWAYS");
            } else {
                snprintf(value, sizeof(value), "INPUT %u HIGH",
                    model.mixAdvanced[itemIndex].conditionInputSlot + 1);
            }
            break;
        case ADV_VALUE_HOLD_ENABLED:
            snprintf(label, sizeof(label), "ACTION BUTTON");
            snprintf(value, sizeof(value), "%s",
                model.throttleHold.enabled ? "ENABLED" : "DISABLED");
            break;
        case ADV_VALUE_HOLD_CONTROL:
            snprintf(label, sizeof(label), "CONTROL CHANNEL");
            ControlAssignment_format(
                model, model.throttleHoldControlSlot,
                value, sizeof(value)
            );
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
        case ADV_VALUE_ABS_CONTROL:
            snprintf(label, sizeof(label), "CONTROL CHANNEL");
            ControlAssignment_format(
                model, model.brakeAbsControlSlot,
                value, sizeof(value)
            );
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
        case ADV_VALUE_ABS_DELAY:
            snprintf(label, sizeof(label), "START DELAY");
            snprintf(value, sizeof(value), "%u ms",
                model.brakeAbsProfessional.delayMs);
            meter = model.brakeAbsProfessional.delayMs / 5;
            break;
        case ADV_VALUE_ABS_DUTY:
            snprintf(label, sizeof(label), "BRAKE DUTY");
            snprintf(value, sizeof(value), "%u%%",
                model.brakeAbsProfessional.dutyPercent);
            meter = model.brakeAbsProfessional.dutyPercent;
            break;
        case ADV_VALUE_ABS_STEERING_MIX:
            snprintf(label, sizeof(label), "STEERING MIX");
            snprintf(value, sizeof(value), "%u%%",
                model.brakeAbsProfessional.steeringMixPercent);
            meter = model.brakeAbsProfessional.steeringMixPercent;
            break;
        case ADV_VALUE_MIX_OFFSET:
            snprintf(label, sizeof(label), "MIX OFFSET");
            snprintf(value, sizeof(value), "%+d%%",
                model.mixProfessional[itemIndex].offsetPercent);
            meter = model.mixProfessional[itemIndex].offsetPercent;
            break;
        case ADV_VALUE_MIX_SPEED:
            snprintf(label, sizeof(label), "MIX SPEED");
            snprintf(value, sizeof(value), "%u%%",
                model.mixProfessional[itemIndex].speedPercent);
            meter = model.mixProfessional[itemIndex].speedPercent;
            break;
        default:
            snprintf(label, sizeof(label), "VALUE");
            snprintf(value, sizeof(value), "---");
            break;
    }

    UiValueEditorField field = {label, value, meter, meter != 0};
    UiManager_showValueEditor(
        "MODEL SETUP", context,
        &field, 1, 0, VALUE_ACTIONS
    );
}
