#include "BasicSettingsView.h"

#include <stdio.h>

#include "ChannelManager.h"
#include "Config.h"
#include "UiManager.h"
#include "RadioInputMap.h"

static const UiValueEditorActions EDIT_ACTIONS = {"-", "", "+"};
static const UiValueEditorActions CALIBRATE_ACTIONS = {"CANCEL", "CAPTURE", ""};
static const UiValueEditorActions CALIBRATION_SAVE_ACTIONS = {"CANCEL", "SAVE", ""};

static const char *editKindLabel(BasicEditKind kind) {
    switch (kind) {
        case BASIC_EDIT_REVERSE:      return "REVERSE";
        case BASIC_EDIT_ENDPOINTS:    return "END POINTS";
        case BASIC_EDIT_TRIM:         return "TRIM";
        case BASIC_EDIT_EXPO:         return "EXPO";
        case BASIC_EDIT_RATE:         return "RATE";
        case BASIC_EDIT_CHANNEL_MAP:  return "OUTPUT MAP";
        default:                      return "MODEL CONTROL";
    }
}

static const char *sourceLabel(ChannelSource source) {
    return RadioInputMap_sourceName(source);
}

static void channelContext(char *buffer, size_t size, int channelIndex) {
    const unsigned channelNumber = channelIndex < 0
        ? 1U
        : channelIndex >= CRSF_CHANNEL_COUNT
            ? (unsigned)CRSF_CHANNEL_COUNT
            : (unsigned)channelIndex + 1U;
    snprintf(buffer, size, "CH%02u", channelNumber);
}

static int rawOutputMeter(uint16_t value) {
    if (value >= CRSF_CHANNEL_MID) {
        const int span = CRSF_CHANNEL_MAX - CRSF_CHANNEL_MID;
        return span > 0
            ? ((int)value - CRSF_CHANNEL_MID) * 100 / span
            : 0;
    }
    const int span = CRSF_CHANNEL_MID - CRSF_CHANNEL_MIN;
    return span > 0
        ? -((CRSF_CHANNEL_MID - (int)value) * 100 / span)
        : 0;
}

void BasicSettingsView_showChannelPick(
    BasicEditKind kind,
    const ModelConfig &model,
    int editingChannel
) {
    static char labels[CRSF_CHANNEL_COUNT][28];
    static const char *items[CRSF_CHANNEL_COUNT];

    for (int channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        if (kind == BASIC_EDIT_REVERSE) {
            snprintf(
                labels[channel],
                sizeof(labels[channel]),
                "CH%02d  %-8s  %s",
                channel + 1,
                sourceLabel(model.channels[channel].source),
                model.channels[channel].reversed ? "REVERSED" : "NORMAL"
            );
        } else {
            snprintf(
                labels[channel],
                sizeof(labels[channel]),
                "CH%02d  %s",
                channel + 1,
                sourceLabel(model.channels[channel].source)
            );
        }
        items[channel] = labels[channel];
    }

    UiManager_showMenuList(
        editKindLabel(kind),
        kind == BASIC_EDIT_CHANNEL_MAP ? "MODEL RECEIVER ROUTING" :
            kind == BASIC_EDIT_REVERSE ? "TAP CHANNEL TO TOGGLE" : "PICK CHANNEL",
        items,
        CRSF_CHANNEL_COUNT,
        editingChannel,
        kind == BASIC_EDIT_REVERSE ? "TAP CHANNEL TO TOGGLE / SAVES ON EXIT" :
            "BACK  |  SELECT"
    );
}

void BasicSettingsView_showReverse(const ChannelConfig &channel, int channelIndex) {
    char context[8];
    channelContext(context, sizeof(context), channelIndex);
    UiValueEditorField fields[] = {
        {"DIRECTION", channel.reversed ? "REVERSED" : "NORMAL", 0, false}
    };
    UiManager_showValueEditor("REVERSE", context, fields, 1, 0, EDIT_ACTIONS);
}

void BasicSettingsView_showEndpoints(
    const ChannelConfig &channel,
    int channelIndex,
    int selectedField,
    bool channelFocused
) {
    char minimum[12];
    char center[12];
    char maximum[12];
    snprintf(minimum, sizeof(minimum), "%u", channel.minOut);
    snprintf(center, sizeof(center), "%u", channel.midOut);
    snprintf(maximum, sizeof(maximum), "%u", channel.maxOut);

    UiValueEditorField fields[] = {
        {"MINIMUM", minimum, rawOutputMeter(channel.minOut), false},
        {"CENTER", center, rawOutputMeter(channel.midOut), false},
        {"MAXIMUM", maximum, rawOutputMeter(channel.maxOut), false}
    };
    UiManager_showChannelEditor(
        "END POINTS",
        channelIndex,
        channelFocused,
        fields,
        3,
        selectedField,
        EDIT_ACTIONS
    );
}

void BasicSettingsView_showTrim(
    const ChannelConfig &channel,
    int channelIndex,
    bool channelFocused
) {
    char value[12];
    snprintf(value, sizeof(value), "%+d%%", channel.trim);
    UiValueEditorField fields[] = {{"CENTER OFFSET", value, channel.trim, true}};
    UiManager_showChannelEditor(
        "TRIM",
        channelIndex,
        channelFocused,
        fields,
        1,
        0,
        EDIT_ACTIONS
    );
}

void BasicSettingsView_showDrExpo(
    const ModelConfig &model,
    int channelIndex,
    bool editingRate
) {
    UiManager_showDrExpoEditor(model, channelIndex, editingRate);
}

void BasicSettingsView_showChannelMap(const ChannelConfig &channel, int channelIndex) {
    char context[8];
    channelContext(context, sizeof(context), channelIndex);
    UiValueEditorField fields[] = {{"INPUT SOURCE", sourceLabel(channel.source), 0, false}};
    UiManager_showValueEditor("OUTPUT MAP", context, fields, 1, 0, EDIT_ACTIONS);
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
    char steering[12];
    char throttle[12];
    snprintf(steering, sizeof(steering), "%u%%", steeringValue);
    snprintf(throttle, sizeof(throttle), "%u%%", throttleValue);

    UiValueEditorField fields[] = {
        {"STEERING", steering, steeringValue * 5, true},
        {"THROTTLE", throttle, throttleValue * 5, true}
    };
    UiManager_showValueEditor(
        "CENTER DEAD ZONE",
        "GLOBAL / ALL MODELS",
        fields,
        2,
        selectedField,
        EDIT_ACTIONS
    );
}

static void capturedValue(
    char *buffer,
    size_t size,
    bool captured,
    int capturedReading,
    bool current,
    int liveValue
) {
    if (current) {
        snprintf(buffer, size, "LIVE %d", liveValue);
    } else if (captured) {
        snprintf(buffer, size, "%d", capturedReading);
    } else {
        snprintf(buffer, size, "---");
    }
}

void BasicSettingsView_showCalibration(
    CalibrationStep step,
    const StickCalibration &working,
    const bool captured[6],
    bool validationError,
    int liveValue
) {
    if (step == CAL_STEP_DONE) {
        char steering[32];
        char throttle[32];
        snprintf(
            steering,
            sizeof(steering),
            "%d/%d/%d",
            working.steering_min,
            working.steering_center,
            working.steering_max
        );
        snprintf(
            throttle,
            sizeof(throttle),
            "%d/%d/%d",
            working.throttle_min,
            working.throttle_center,
            working.throttle_max
        );
        UiValueEditorField fields[] = {
            {"STEERING", steering, 0, false},
            {"THROTTLE", throttle, 0, false}
        };
        UiManager_showValueEditor(
            "CALIBRATION READY",
            "REVIEW",
            fields,
            2,
            -1,
            CALIBRATION_SAVE_ACTIONS
        );
        return;
    }

    const bool steering = step <= CAL_STEP_STEERING_MAX;
    const int firstCapture = steering ? 0 : 3;
    const int selected = steering ? (int)step : (int)step - 3;
    const int readings[3] = {
        steering ? working.steering_min : working.throttle_min,
        steering ? working.steering_center : working.throttle_center,
        steering ? working.steering_max : working.throttle_max
    };
    const char *labels[3] = {
        steering ? "FULL LEFT" : "REVERSE",
        "CENTER",
        steering ? "FULL RIGHT" : "FORWARD"
    };
    char values[3][20];
    UiValueEditorField fields[3];

    for (int i = 0; i < 3; i++) {
        capturedValue(
            values[i],
            sizeof(values[i]),
            captured[firstCapture + i],
            readings[i],
            i == selected,
            liveValue
        );
        fields[i] = {labels[i], values[i], 0, false};
    }

    char context[20];
    const unsigned stepNumber = (unsigned)((uint8_t)step + 1U);
    snprintf(
        context,
        sizeof(context),
        "%s %u/6",
        steering ? "STEERING" : "THROTTLE",
        stepNumber
    );
    UiManager_showValueEditor(
        validationError ? "INVALID" : "CALIBRATION",
        context,
        fields,
        3,
        selected,
        CALIBRATE_ACTIONS
    );
}
