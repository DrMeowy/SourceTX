#include "ControlRouter.h"

#include "AxisCalibration.h"
#include "ChannelValueUtils.h"
#include "RadioControlSettingsStore.h"
#include "RadioInputMap.h"
#include "SharedState.h"

namespace {

bool calibrationAxisValid(const RadioInputSlotSettings &input) {
    return input.minimum < input.center && input.center < input.maximum;
}

bool endpointsValid(const ChannelConfig &config) {
    return config.minOut < config.midOut && config.midOut < config.maxOut;
}

bool inputSourceUsable(const RadioInputSlotSettings &input) {
    if (input.function == RADIO_INPUT_DISABLED || input.gpio == -1) {
        return false;
    }
    if (!RadioInputMap_isSupportedGpio(input.gpio)) return false;
    if (RadioInputMap_usesSecondaryGpio(input.function)) {
        return input.secondaryGpio >= 0 &&
            input.secondaryGpio != RADIO_INPUT_GPIO_TOUCH &&
            RadioInputMap_isSupportedGpio(input.secondaryGpio) &&
            input.secondaryGpio != input.gpio;
    }
    return !RadioInputMap_isAnalog(input.function) ||
        calibrationAxisValid(input);
}

RadioControlSettings currentInputMap() {
    RadioControlSettings settings;
    if (!SharedState_getRadioControlSettings(settings, 0)) {
        settings = RadioControlSettingsStore_defaults();
    }
    return settings;
}

}  // namespace

int ControlRouter_rawForFunction(
    const InputSnapshot &inputs,
    const RadioControlSettings &inputMap,
    RadioInputFunction function
) {
    const int8_t slot = RadioInputMap_findFunction(inputMap, function);
    return slot >= 0 ? inputs.radioRaw[slot] : ADC_MAX_VALUE / 2;
}

ControlRouteValidation ControlRouter_validateModel(
    const ModelConfig &model,
    const RadioControlSettings &inputMap
) {
    ControlRouteValidation result;
    const int8_t steeringSlot = RadioInputMap_findFunction(
        inputMap,
        RADIO_INPUT_STEERING
    );
    const int8_t throttleSlot = RadioInputMap_findFunction(
        inputMap,
        RADIO_INPUT_THROTTLE
    );

    for (int channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        const ChannelConfig &config = model.channels[channel];
        const int8_t slot = RadioInputMap_sourceToSlot(config.source);

        if (config.source != SRC_NONE) {
            const bool validSource = slot >= 0 &&
                inputSourceUsable(inputMap.inputs[slot]);
            if (!validSource) {
                result.issues |= CONTROL_ROUTE_SOURCE_INVALID;
                if (result.firstInvalidOutputChannel < 0) {
                    result.firstInvalidOutputChannel = (int8_t)channel;
                }
                result.invalidSourceAssignments++;
            }
        }

        if (slot == steeringSlot && steeringSlot >= 0) {
            if (result.steeringOutputChannel < 0) {
                result.steeringOutputChannel = (int8_t)channel;
            }
            result.steeringAssignments++;
        } else if (slot == throttleSlot && throttleSlot >= 0) {
            if (result.throttleOutputChannel < 0) {
                result.throttleOutputChannel = (int8_t)channel;
            }
            result.throttleAssignments++;
        }

        if (config.source != SRC_NONE && !endpointsValid(config)) {
            result.issues |= CONTROL_ROUTE_ENDPOINTS_INVALID;
        }
    }

    if (steeringSlot < 0 || result.steeringAssignments == 0) {
        result.issues |= CONTROL_ROUTE_STEERING_MISSING;
    } else if (result.steeringAssignments > 1) {
        result.issues |= CONTROL_ROUTE_STEERING_DUPLICATE;
    }
    if (throttleSlot < 0 || result.throttleAssignments == 0) {
        result.issues |= CONTROL_ROUTE_THROTTLE_MISSING;
    } else if (result.throttleAssignments > 1) {
        result.issues |= CONTROL_ROUTE_THROTTLE_DUPLICATE;
    }
    if ((steeringSlot >= 0 &&
         !calibrationAxisValid(inputMap.inputs[steeringSlot])) ||
        (throttleSlot >= 0 &&
         !calibrationAxisValid(inputMap.inputs[throttleSlot]))) {
        result.issues |= CONTROL_ROUTE_CALIBRATION_INVALID;
    }
    return result;
}

ControlRouteValidation ControlRouter_validateModel(const ModelConfig &model) {
    return ControlRouter_validateModel(model, currentInputMap());
}

ControlRouteSnapshot ControlRouter_buildSnapshot(
    const ModelConfig &model,
    const RcChannelState &channels,
    const RadioControlSettings &inputMap
) {
    ControlRouteSnapshot snapshot;
    snapshot.validation = ControlRouter_validateModel(model, inputMap);
    const int8_t steeringSlot = RadioInputMap_findFunction(
        inputMap,
        RADIO_INPUT_STEERING
    );
    const int8_t throttleSlot = RadioInputMap_findFunction(
        inputMap,
        RADIO_INPUT_THROTTLE
    );

    if (steeringSlot >= 0) {
        const RadioInputSlotSettings &input = inputMap.inputs[steeringSlot];
        snapshot.steeringInputSlot = steeringSlot;
        snapshot.steeringGpio = input.gpio;
        snapshot.rawSteeringPin = channels.rawInputs[steeringSlot];
        snapshot.filteredSteeringPin = channels.filteredInputs[steeringSlot];
        snapshot.logicalSteeringRaw = snapshot.rawSteeringPin;
        snapshot.logicalSteeringFiltered = snapshot.filteredSteeringPin;
        snapshot.steeringCalibratedPercent =
            ChannelValueUtils_toSignedPercent(AxisCalibration_applyDirection(
                AxisCalibration_toCrsf(
                    snapshot.logicalSteeringFiltered,
                    input.minimum,
                    input.center,
                    input.maximum,
                    input.deadZonePercent
                ),
                input.calibratedInverted
            ));
    }
    if (throttleSlot >= 0) {
        const RadioInputSlotSettings &input = inputMap.inputs[throttleSlot];
        snapshot.throttleInputSlot = throttleSlot;
        snapshot.throttleGpio = input.gpio;
        snapshot.rawThrottlePin = channels.rawInputs[throttleSlot];
        snapshot.filteredThrottlePin = channels.filteredInputs[throttleSlot];
        snapshot.logicalThrottleRaw = snapshot.rawThrottlePin;
        snapshot.logicalThrottleFiltered = snapshot.filteredThrottlePin;
        snapshot.throttleCalibratedPercent =
            ChannelValueUtils_toSignedPercent(AxisCalibration_applyDirection(
                AxisCalibration_toCrsf(
                    snapshot.logicalThrottleFiltered,
                    input.minimum,
                    input.center,
                    input.maximum,
                    input.deadZonePercent
                ),
                input.calibratedInverted
            ));
    }

    const int steeringChannel = snapshot.validation.steeringOutputChannel;
    if (steeringChannel >= 0) {
        snapshot.steeringFinalPercent = ChannelValueUtils_toSignedPercent(
            channels.channels[steeringChannel]
        );
    }
    const int throttleChannel = snapshot.validation.throttleOutputChannel;
    if (throttleChannel >= 0) {
        snapshot.throttleFinalPercent = ChannelValueUtils_toSignedPercent(
            channels.channels[throttleChannel]
        );
    }
    return snapshot;
}

ControlRouteSnapshot ControlRouter_buildSnapshot(
    const ModelConfig &model,
    const RcChannelState &channels
) {
    return ControlRouter_buildSnapshot(model, channels, currentInputMap());
}
