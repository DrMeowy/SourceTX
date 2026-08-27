#include "BasicSettingsView.h"

#include <stdio.h>

#include "ChannelManager.h"
#include "ChannelValueUtils.h"
#include "Config.h"
#include "ModelManager.h"
#include "SharedState.h"
#include "UiManager.h"
#include "RadioInputMap.h"

static const UiValueEditorActions EDIT_ACTIONS = {"-", "", "+"};

static const char *editKindLabel(BasicEditKind kind) {
    switch (kind) {
        case BASIC_EDIT_REVERSE:      return "REVERSE";
        case BASIC_EDIT_ENDPOINTS:    return "END POINTS";
        case BASIC_EDIT_TRIM:         return "TRIM";
        case BASIC_EDIT_EXPO:         return "EXPO";
        default:                      return "MODEL CONTROL";
    }
}

static const char *controlRoleLabel(
    ChannelSource source,
    const RadioControlSettings &inputs
) {
    const int8_t slot = RadioInputMap_sourceToSlot(source);
    return slot >= 0
        ? RadioInputMap_functionName(inputs.inputs[slot].function)
        : "UNASSIGNED";
}

void BasicSettingsView_refreshChannelLive(int channelIndex) {
    if (channelIndex < 0 || channelIndex >= CRSF_CHANNEL_COUNT) return;
    RcChannelState snapshot{};
    if (!SharedState_getRcSnapshot(snapshot, 0)) return;
    UiManager_updateChannelEditorLive(
        ChannelValueUtils_toSignedPercent(snapshot.channels[channelIndex])
    );
}

void BasicSettingsView_showChannelPick(
    BasicEditKind kind,
    const ModelConfig &model,
    const RadioControlSettings &inputs,
    int editingChannel
) {
    static char labels[CRSF_CHANNEL_COUNT][40];
    static const char *items[CRSF_CHANNEL_COUNT];
    static bool reverseValues[CRSF_CHANNEL_COUNT];

    for (int channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        if (kind == BASIC_EDIT_REVERSE) {
            snprintf(
                labels[channel],
                sizeof(labels[channel]),
                "CH%02d  %s",
                channel + 1,
                controlRoleLabel(model.channels[channel].source, inputs)
            );
            reverseValues[channel] = model.channels[channel].reversed;
        } else {
            snprintf(
                labels[channel],
                sizeof(labels[channel]),
                "CH%02d  %s",
                channel + 1,
                controlRoleLabel(model.channels[channel].source, inputs)
            );
        }
        items[channel] = labels[channel];
    }

    if (kind == BASIC_EDIT_REVERSE) {
        UiManager_showChannelToggles(
            "REVERSE",
            items,
            reverseValues,
            editingChannel
        );
        return;
    }

    UiManager_showMenuList(
        editKindLabel(kind),
        "PICK CHANNEL",
        items,
        CRSF_CHANNEL_COUNT,
        editingChannel,
        "BACK  |  SELECT"
    );
}

void BasicSettingsView_showEndpoints(
    const ChannelConfig &channel,
    int channelIndex,
    int selectedField,
    bool channelFocused
) {
    const RadioControlSettings controls =
        ModelManager_getRadioControlSettings();
    const int8_t sourceSlot = RadioInputMap_sourceToSlot(channel.source);
    const RadioInputFunction role = sourceSlot >= 0
        ? controls.inputs[sourceSlot].function
        : RADIO_INPUT_DISABLED;
    const char *negativeLabel = role == RADIO_INPUT_STEERING
        ? "LEFT LIMIT"
        : role == RADIO_INPUT_THROTTLE ? "BRAKE LIMIT" : "- LIMIT";
    const char *positiveLabel = role == RADIO_INPUT_STEERING
        ? "RIGHT LIMIT"
        : role == RADIO_INPUT_THROTTLE ? "FORWARD LIMIT" : "+ LIMIT";

    // Labels follow physical direction after reversal.
    const bool negativeUsesUpper = channel.reversed;
    const bool positiveUsesUpper = !channel.reversed;
    const int negativePercent =
        ChannelValueUtils_endpointPercent(channel, negativeUsesUpper);
    const int positivePercent =
        ChannelValueUtils_endpointPercent(channel, positiveUsesUpper);
    char negative[12];
    char positive[12];
    snprintf(negative, sizeof(negative), "%d%%", negativePercent);
    snprintf(positive, sizeof(positive), "%d%%", positivePercent);

    const UiValueEditorField fields[] = {
        {negativeLabel, negative, -negativePercent, true},
        {positiveLabel, positive, positivePercent, true}
    };
    UiManager_showChannelEditor(
        "END POINTS",
        channelIndex,
        channelFocused,
        fields,
        2,
        selectedField,
        EDIT_ACTIONS
    );
    BasicSettingsView_refreshChannelLive(channelIndex);
}

void BasicSettingsView_showTrim(
    const ModelConfig &model,
    int channelIndex,
    bool channelFocused,
    bool digitalTrim,
    int selectedField
) {
    const ChannelConfig &channel = model.channels[channelIndex];
    char value[12];
    char step[12];
    const char *const tabs[] = {"DIGITAL TRIM", "SUBTRIM"};
    UiValueEditorField fields[2];
    int fieldCount = 1;
    if (digitalTrim) {
        snprintf(value, sizeof(value), "%+d%%",
            model.digitalTrimPercent[channelIndex]);
        snprintf(step, sizeof(step), "%u%%",
            model.digitalTrimStepPercent[channelIndex]);
        fields[0] = {"TRIM POSITION", value,
            model.digitalTrimPercent[channelIndex], true};
        fields[1] = {"BUTTON STEP", step,
            model.digitalTrimStepPercent[channelIndex], false};
        fieldCount = 2;
    } else {
        snprintf(value, sizeof(value), "%+d%%", channel.trim);
        fields[0] = {"SERVO CENTER", value, channel.trim, true};
    }
    UiManager_showTabbedChannelEditor(
        "TRIM / SUBTRIM",
        channelIndex,
        channelFocused,
        tabs,
        2,
        digitalTrim ? 0 : 1,
        fields,
        fieldCount,
        selectedField,
        EDIT_ACTIONS
    );
    BasicSettingsView_refreshChannelLive(channelIndex);
}

void BasicSettingsView_showDrExpo(
    const ModelConfig &model,
    int channelIndex,
    bool editingRate,
    bool positiveSide
) {
    UiManager_showDrExpoEditor(
        model, channelIndex, editingRate, positiveSide);
}

void BasicSettingsView_showDeadZone(
    const RadioControlSettings &settings,
    int selectedField
) {
    const int8_t steeringSlot = RadioInputMap_findFunction(
        settings,
        RADIO_INPUT_STEERING
    );
    const int8_t throttleSlot = RadioInputMap_findFunction(
        settings,
        RADIO_INPUT_THROTTLE
    );
    const uint8_t steeringValue = steeringSlot >= 0
        ? settings.inputs[steeringSlot].deadZonePercent
        : 0;
    const uint8_t throttleValue = throttleSlot >= 0
        ? settings.inputs[throttleSlot].deadZonePercent
        : 0;
    static char labels[2][28];
    static const char *items[2];
    snprintf(labels[0], sizeof(labels[0]),
        "STEERING %u%%", steeringValue);
    snprintf(labels[1], sizeof(labels[1]),
        "THROTTLE %u%%", throttleValue);
    items[0] = labels[0];
    items[1] = labels[1];
    const UiInlineSliderSpec sliders[] = {
        {0, 0, 20, steeringValue, 1, UI_DEAD_ZONE_STEERING_BASE, 180},
        {1, 0, 20, throttleValue, 1, UI_DEAD_ZONE_THROTTLE_BASE, 180}
    };
    UiManager_showMenuListWithControls(
        "CENTER DEAD ZONE",
        "GLOBAL / ALL MODELS",
        items,
        2,
        selectedField,
        "CENTER INPUTS REMAIN FIXED AT NEUTRAL",
        nullptr,
        0,
        sliders,
        2
    );
}
