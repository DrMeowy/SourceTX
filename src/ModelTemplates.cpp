#include "ModelTemplates.h"

#include <string.h>

#include "SharedState.h"
#include "ModelDefaults.h"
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
    // Two drive outputs receive throttle as their base signal with native
    // differential tank mixing managed by the Dual ESC engine.
    model.channels[0].source = throttle;
    model.channels[1].source = SRC_NONE;
    model.dualEsc.enabled = true;
    model.dualEsc.mode = DUAL_ESC_TANK_SKID_STEER;
    model.dualEsc.primaryChannel = 0;    // CH1 Left
    model.dualEsc.secondaryChannel = 1;  // CH2 Right
    model.dualEsc.diffThrustGainPercent = 50;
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
    const ModelTimerConfig preservedTimer2 = model.timer2;
    const DashboardConfig preservedDashboard = model.dashboard;
    const int8_t preservedTimerStartChannels[2] = {
        model.timerButtonStartChannel[0],
        model.timerButtonStartChannel[1]
    };

    ModelConfig configured = ModelDefaults::model();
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
    configured.timer2 = preservedTimer2;
    configured.dashboard = preservedDashboard;
    for (uint8_t timer = 0; timer < 2; timer++) {
        configured.timerButtonStartChannel[timer] =
            preservedTimerStartChannels[timer];
    }
    model = configured;
    return true;
}
