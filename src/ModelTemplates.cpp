#include "ModelTemplates.h"

#include <string.h>

#include "SharedState.h"
#include "RadioControlSettingsStore.h"
#include "RadioInputMap.h"

namespace {

void configureStandardSurface(
    ModelConfig &model,
    ChannelSource steering,
    ChannelSource throttle
) {
    model.channels[0].source = steering;
    model.channels[1].source = throttle;
}

void configureFourWheelSteer(
    ModelConfig &model,
    ChannelSource steering,
    ChannelSource throttle
) {
    model.channels[0].source = steering;
    model.channels[1].source = throttle;
    model.channels[2].source = SRC_NONE;
    model.channels[2].reversed = false;
    model.fourWheelSteer.enabled = true;
    model.fourWheelSteer.mode = FOUR_WS_COUNTER_PHASE;
    model.fourWheelSteer.frontChannel = 0;
    model.fourWheelSteer.rearChannel = 2;
    model.fourWheelSteer.rearRatePercent = 100;
}

void configureDualMotor(
    ModelConfig &model,
    ChannelSource throttle
) {
    // Two drive outputs receive throttle as their base signal. Opposing
    // steering mixes provide differential/tank steering with output limiting
    // already enforced by the bounded mixer engine.
    model.channels[0].source = throttle;
    model.channels[1].source = throttle;

    model.mixes[0].enabled = true;
    model.mixes[0].source = MODEL_MIX_STEERING;
    model.mixes[0].destinationChannel = 0;
    model.mixes[0].weightPercent = 100;

    model.mixes[1].enabled = true;
    model.mixes[1].source = MODEL_MIX_STEERING;
    model.mixes[1].destinationChannel = 1;
    model.mixes[1].weightPercent = -100;
}

}  // namespace

const char *ModelTemplates_name(ModelTemplateId templateId) {
    switch (templateId) {
        case MODEL_TEMPLATE_STANDARD_SURFACE: return "STANDARD CAR / BOAT";
        case MODEL_TEMPLATE_FOUR_WHEEL_STEER: return "4WS CRAWLER";
        case MODEL_TEMPLATE_DUAL_MOTOR:       return "DUAL ESC / TRACKED";
        default:                              return "UNKNOWN TEMPLATE";
    }
}

const char *ModelTemplates_detail(ModelTemplateId templateId) {
    switch (templateId) {
        case MODEL_TEMPLATE_STANDARD_SURFACE:
            return "CH1 STEER  CH2 THROTTLE";
        case MODEL_TEMPLATE_FOUR_WHEEL_STEER:
            return "CH1 FRONT  CH2 THR  CH3 REAR";
        case MODEL_TEMPLATE_DUAL_MOTOR:
            return "CH1 LEFT  CH2 RIGHT  TANK MIX";
        default:
            return "INVALID TEMPLATE";
    }
}

bool ModelTemplates_apply(ModelConfig &model, ModelTemplateId templateId) {
    if (templateId >= MODEL_TEMPLATE_COUNT) return false;

    char preservedName[sizeof(model.name)];
    memcpy(preservedName, model.name, sizeof(preservedName));
    preservedName[sizeof(preservedName) - 1] = '\0';
    const StickCalibration preservedCalibration = model.calibration;
    const uint8_t preservedSteeringDeadZone = model.steeringDeadZonePercent;
    const uint8_t preservedThrottleDeadZone = model.throttleDeadZonePercent;
    const ModelTimerConfig preservedTimer = model.timer;

    ModelConfig configured = SharedState_defaultModel();
    RadioControlSettings inputs;
    if (!SharedState_getRadioControlSettings(inputs, 0)) {
        inputs = RadioControlSettingsStore_defaults();
    }
    const int8_t steeringSlot = RadioInputMap_findFunction(
        inputs,
        RADIO_INPUT_STEERING
    );
    const int8_t throttleSlot = RadioInputMap_findFunction(
        inputs,
        RADIO_INPUT_THROTTLE
    );
    const ChannelSource steeringSource = steeringSlot >= 0
        ? RadioInputMap_slotToSource(steeringSlot)
        : SRC_NONE;
    const ChannelSource throttleSource = throttleSlot >= 0
        ? RadioInputMap_slotToSource(throttleSlot)
        : SRC_NONE;
    for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        configured.channels[channel].source = SRC_NONE;
    }

    switch (templateId) {
        case MODEL_TEMPLATE_STANDARD_SURFACE:
            configureStandardSurface(
                configured,
                steeringSource,
                throttleSource
            );
            break;
        case MODEL_TEMPLATE_FOUR_WHEEL_STEER:
            configureFourWheelSteer(
                configured,
                steeringSource,
                throttleSource
            );
            break;
        case MODEL_TEMPLATE_DUAL_MOTOR:
            configureDualMotor(configured, throttleSource);
            break;
        default:
            return false;
    }

    memcpy(configured.name, preservedName, sizeof(configured.name));
    configured.name[sizeof(configured.name) - 1] = '\0';
    configured.calibration = preservedCalibration;
    configured.steeringDeadZonePercent = preservedSteeringDeadZone;
    configured.throttleDeadZonePercent = preservedThrottleDeadZone;
    configured.timer = preservedTimer;
    model = configured;
    return true;
}
