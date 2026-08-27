#include "ChannelManager.h"
#include "AxisCalibration.h"
#include "ChannelValueUtils.h"
#include "Config.h"
#include "Debug.h"
#include "ModelSignalProcessor.h"
#include "RadioInputMap.h"
#include "RuntimeSafety.h"
#include "SharedState.h"

void ChannelManager_begin() {
    DEBUG_PRINTLN("[SYSTEM] ChannelManager ready");
}

uint16_t ChannelManager_adcToCrsfCalibrated(
    int value,
    int minVal,
    int centerVal,
    int maxVal,
    uint8_t deadZonePercent
) {
    return AxisCalibration_toCrsf(
        value,
        minVal,
        centerVal,
        maxVal,
        deadZonePercent
    );
}

// Symmetric cubic expo; endpoints remain unchanged.
// y = x*(1-e) + x^3*e            (x, y in [-1,1], e in [0,1])

uint16_t ChannelManager_applyChannelConfig(
    uint16_t baseValue,
    const ChannelConfig &config
) {
    int32_t normalized = ChannelValueUtils_toSignedMeter(baseValue);

    if (config.reversed) {
        normalized = -normalized;
    }

    // Shape around neutral before applying trim and endpoints.
    normalized = ChannelValueUtils_applySignedExpo(normalized, config.expo);

    // Rate: 100 = full travel, 50 = half travel.
    uint8_t rate = config.rate;
    if (rate > 100) rate = 100;
    normalized = (normalized * rate) / 100;

    // Subtrim follows rate and expo.
    normalized += ((int32_t)config.trim * 10);

    return ChannelValueUtils_applyEndpoints(normalized, config);
}

uint16_t ChannelManager_applyChannelConfigProfessional(
    uint16_t baseValue,
    const ChannelConfig &config,
    const DirectionalChannelResponse &response,
    int8_t digitalTrimPercent
) {
    int32_t normalized = ChannelValueUtils_toSignedMeter(baseValue);
    const bool positivePhysicalSide = normalized >= 0;
    const int8_t expo = positivePhysicalSide
        ? response.positiveExpoPercent
        : response.negativeExpoPercent;
    const uint8_t rate = positivePhysicalSide
        ? response.positiveRatePercent
        : response.negativeRatePercent;

    normalized = ChannelValueUtils_applySignedExpo(normalized, expo);
    normalized = normalized * constrain((int)rate, 0, 100) / 100;
    if (config.reversed) normalized = -normalized;

    // Digital trim is the driver's quick adjustment. Subtrim remains the
    // installation center offset stored in ChannelConfig::trim.
    normalized += (int32_t)constrain((int)digitalTrimPercent, -100, 100) * 10;
    normalized += (int32_t)constrain((int)config.trim, -100, 100) * 10;
    return ChannelValueUtils_applyEndpoints(normalized, config);
}

void ChannelManager_buildChannels(
    const int inputValues[RADIO_INPUT_SLOT_COUNT],
    const RadioControlSettings &inputMap,
    const ModelConfig &model,
    uint16_t outChannels[CRSF_CHANNEL_COUNT]
) {
    // Mutable slew, ABS, and mix state belongs exclusively to this core-0
    // frame boundary. UI/model changes only publish an atomic reset request.
    ModelSignalProcessor_serviceDynamicReset();
    uint16_t inputCrsf[RADIO_INPUT_SLOT_COUNT];
    uint16_t steeringCrsf = CRSF_CHANNEL_MID;
    uint16_t throttleCrsf = CRSF_CHANNEL_MID;
    const bool controlInhibited = RuntimeSafety_isControlInhibitActive();

    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        const RadioInputSlotSettings &input = inputMap.inputs[slot];
        uint16_t value = CRSF_CHANNEL_MID;

        if (RadioInputMap_isSystemAction(input.function)) {
            // System actions stay on core 1 and do not drive receiver outputs.
            value = CRSF_CHANNEL_MID;
        } else if (input.function == RADIO_INPUT_SWITCH_2POS ||
            input.function == RADIO_INPUT_BUTTON ||
            input.function == RADIO_INPUT_ARM_SWITCH) {
            value = inputValues[slot] >= ADC_MAX_VALUE / 2
                ? CRSF_CHANNEL_MAX
                : CRSF_CHANNEL_MIN;
        } else if (input.function == RADIO_INPUT_SWITCH_3POS_ANALOG) {
            const int lower = (input.minimum + input.center) / 2;
            const int upper = (input.center + input.maximum) / 2;
            if (inputValues[slot] < lower) value = CRSF_CHANNEL_MIN;
            else if (inputValues[slot] > upper) value = CRSF_CHANNEL_MAX;
            else value = CRSF_CHANNEL_MID;
            value = AxisCalibration_applyDirection(
                value,
                input.calibratedInverted
            );
        } else if (input.function == RADIO_INPUT_SWITCH_3POS_DIGITAL) {
            if (inputValues[slot] == RADIO_INPUT_INVALID_DIGITAL_STATE) {
                value = CRSF_CHANNEL_MID;
            } else if (inputValues[slot] < ADC_MAX_VALUE / 4) {
                value = CRSF_CHANNEL_MIN;
            } else if (inputValues[slot] > ADC_MAX_VALUE * 3 / 4) {
                value = CRSF_CHANNEL_MAX;
            } else {
                value = CRSF_CHANNEL_MID;
            }
            value = AxisCalibration_applyDirection(
                value,
                input.calibratedInverted
            );
        } else if (input.function != RADIO_INPUT_DISABLED) {
            value = ChannelManager_adcToCrsfCalibrated(
                inputValues[slot],
                input.minimum,
                input.center,
                input.maximum,
                input.deadZonePercent
            );
            value = AxisCalibration_applyDirection(
                value,
                input.calibratedInverted
            );
        }

        inputCrsf[slot] = value;
    }

    // Sensor-driven controls do not need a 250 Hz telemetry mutex read. Cache a fresh snapshot at 50 Hz on this
    // core so telemetry cannot add avoidable contention to every channel deadline.
    static TelemetryState cachedTelemetry;
    static uint32_t telemetrySampleMs = 0;
    static bool haveTelemetry = false;
    const uint32_t nowMs = millis();
    if (!haveTelemetry || nowMs - telemetrySampleMs >= 20U) {
        TelemetryState nextTelemetry;
        if (SharedState_getTelemetry(nextTelemetry, 0)) {
            cachedTelemetry = nextTelemetry;
            haveTelemetry = true;
        }
        telemetrySampleMs = nowMs;
    }
    const TelemetryState &telem = cachedTelemetry;
    const bool telemOk = haveTelemetry;

    // Resolve steering before throttle because ABS mixing uses the current steering value.
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        if (inputMap.inputs[slot].function != RADIO_INPUT_STEERING) continue;
        uint16_t value = ModelSignalProcessor_applyDriveProfile(
            inputCrsf[slot], model.driveProfiles,
            model.driveProfileBrakeRatePercent, true);
        value = ModelSignalProcessor_applySteeringSpeed(
            value, model.steeringSpeed);

        const bool speedValid = telemOk && telem.online &&
            telem.groundSpeedDeciKph > 0;
        const uint16_t currentSpeed = speedValid
            ? (uint16_t)(telem.groundSpeedDeciKph / 10) : 0;
        value = ModelSignalProcessor_applySpeedSteering(
            value, model.speedSteering, currentSpeed, speedValid);

        value = RuntimeSafety_applySteering(value);
        inputCrsf[slot] = value;
        steeringCrsf = value;
    }
    ThrottlePunchConfig runtimePunch = model.throttlePunch;
    CruiseControlConfig runtimeCruise = model.cruiseControl;
    NeutralDragBrakeConfig runtimeDragBrake = model.dragBrake;
    BrakeBiasConfig runtimeBrakeBias = model.brakeBias;

    for (uint8_t assignmentIndex = 0;
         assignmentIndex < MODEL_CONTROL_ASSIGNMENT_COUNT;
         assignmentIndex++) {
        const ModelControlAssignment &assignment =
            model.controlAssignments[assignmentIndex];
        if (assignment.inputSlot < 0 ||
            assignment.inputSlot >= RADIO_INPUT_SLOT_COUNT) continue;
        int32_t control = ChannelValueUtils_toSignedMeter(
            inputCrsf[assignment.inputSlot]
        );
        if (assignment.reversed) control = -control;

        if (assignment.action == MODEL_CONTROL_PUNCH_DIAL) {
            runtimePunch.punchPercent = (uint8_t)constrain(
                map(control, -1000, 1000, 0, 100), 0L, 100L);
        } else if (assignment.action == MODEL_CONTROL_CRUISE_SPEED_DIAL) {
            runtimeCruise.targetPercent = (uint8_t)constrain(
                map(control, -1000, 1000, 1, 100), 1L, 100L);
        } else if (assignment.action == MODEL_CONTROL_DRAG_BRAKE_DIAL) {
            runtimeDragBrake.brakePercent = (uint8_t)constrain(
                map(control, -1000, 1000, 0, 100), 0L, 100L);
        } else if (assignment.action == MODEL_CONTROL_BRAKE_BIAS_DIAL) {
            runtimeBrakeBias.balancePercent = (int8_t)constrain(
                map(control, -1000, 1000, -100, 100), -100L, 100L);
        }
    }

    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        if (inputMap.inputs[slot].function != RADIO_INPUT_THROTTLE) continue;
        const uint16_t physicalThrottle = inputCrsf[slot];
        uint16_t value = ModelSignalProcessor_applyThrottleCurve(
            physicalThrottle, model.throttleCurve);
        value = ModelSignalProcessor_applyThrottlePunch(
            value, runtimePunch);
        value = ModelSignalProcessor_applyIdleUpAndCut(
            value, model.idleUp, model.engineCut, inputCrsf);
        value = ModelSignalProcessor_applyCruiseControl(
            value, runtimeCruise, inputCrsf);
        // The shared temperature reading feeds both thermal inputs.
        const bool temperatureFresh = telem.temperatureSeen &&
            nowMs - telem.temperatureUpdateMs <
                OPTIONAL_TELEMETRY_TIMEOUT_MS;
        const bool currentFresh = telem.receiverBatteryValid &&
            nowMs - telem.receiverBatteryUpdateMs <
                RECEIVER_BATTERY_TIMEOUT_MS;
        const int16_t tempC = temperatureFresh
            ? (int16_t)(telem.temperatureDeciC / 10) : -1;
        const uint16_t currentAmps = currentFresh
            ? (uint16_t)(telem.receiverCurrentMa / 1000) : 0;
        const bool linkTelemetryFresh = telemOk && telem.online;
        value = ModelSignalProcessor_applyThermalProtection(
            value, model.thermalProtection,
            tempC, tempC, currentAmps,
            linkTelemetryFresh && temperatureFresh,
            linkTelemetryFresh && currentFresh);
        value = ModelSignalProcessor_applyDragBrake(
            value, runtimeDragBrake);
        value = ModelSignalProcessor_applyDriveProfile(
            value, model.driveProfiles,
            model.driveProfileBrakeRatePercent, false);
        value = ModelSignalProcessor_applyThrottleSpeed(
            value, model.throttleSpeed);
        value = ModelSignalProcessor_applyBrakeAbsProfessional(
            value, physicalThrottle, steeringCrsf,
            model.brakeAbs, model.brakeAbsProfessional);
        value = RuntimeSafety_applyThrottle(value);
        inputCrsf[slot] = value;
        throttleCrsf = value;
    }

    uint16_t baseValues[CRSF_CHANNEL_COUNT];
    for (int i = 0; i < CRSF_CHANNEL_COUNT; i++) {
        uint16_t baseValue = CRSF_CHANNEL_MID;

        const int8_t slot = RadioInputMap_sourceToSlot(
            model.channels[i].source
        );
        if (slot >= 0) baseValue = inputCrsf[slot];

        baseValues[i] = baseValue;
    }

    // Establish special steering and motor outputs first. Mixes are additive and must
    // be the final shaping layer so 4WS or Dual ESC targets are not silently overwritten.
    ModelSignalProcessor_applyFourWheelSteer(
        steeringCrsf,
        model.fourWheelSteer,
        baseValues
    );
    ModelSignalProcessor_applyDualEsc(
        throttleCrsf,
        steeringCrsf,
        model.dualEsc,
        inputCrsf,
        baseValues
    );
    ModelSignalProcessor_applyBrakeBias(
        throttleCrsf,
        steeringCrsf,
        runtimeBrakeBias,
        baseValues
    );
    ModelSignalProcessor_applyAuxControls(
        model.auxControl,
        inputCrsf,
        baseValues
    );
    // During startup or a runtime fault, steering/throttle-derived mixes are also held neutral. Otherwise an
    // inhibited primary axis could still move a mixed motor or servo output.
    if (!controlInhibited) {
        ModelSignalProcessor_applyMixes(
            steeringCrsf,
            throttleCrsf,
            inputCrsf,
            model,
            baseValues
        );
    }
    GyroGainConfig runtimeGyro = model.gyroGain;
    for (uint8_t assignmentIndex = 0;
         assignmentIndex < MODEL_CONTROL_ASSIGNMENT_COUNT;
         assignmentIndex++) {
        const ModelControlAssignment &assignment =
            model.controlAssignments[assignmentIndex];
        if (assignment.action == MODEL_CONTROL_GYRO_GAIN &&
            assignment.inputSlot >= 0 &&
            assignment.inputSlot < RADIO_INPUT_SLOT_COUNT) {
            runtimeGyro.controlSlot = assignment.inputSlot;
            runtimeGyro.reversed = assignment.reversed;
            break;
        }
    }
    ModelSignalProcessor_applyGyroGain(
        runtimeGyro,
        inputCrsf,
        baseValues
    );

    // Throttle hold and inhibits also dominate steering-derived throttle mixes.
    if (RuntimeSafety_isThrottleOverrideActive()) {
        for (int i = 0; i < CRSF_CHANNEL_COUNT; i++) {
            const int8_t slot = RadioInputMap_sourceToSlot(
                model.channels[i].source
            );
            if (slot >= 0 &&
                inputMap.inputs[slot].function == RADIO_INPUT_THROTTLE) {
                baseValues[i] = throttleCrsf;
            }
        }
        if (model.dualEsc.enabled) {
            if (model.dualEsc.primaryChannel < CRSF_CHANNEL_COUNT) {
                baseValues[model.dualEsc.primaryChannel] = throttleCrsf;
            }
            if (model.dualEsc.secondaryChannel < CRSF_CHANNEL_COUNT) {
                baseValues[model.dualEsc.secondaryChannel] = throttleCrsf;
            }
        }
    }

    for (int i = 0; i < CRSF_CHANNEL_COUNT; i++) {
        DirectionalChannelResponse runtimeResponse = model.response[i];
        int8_t runtimeTrim = model.digitalTrimPercent[i];
        for (uint8_t assignmentIndex = 0;
             assignmentIndex < MODEL_CONTROL_ASSIGNMENT_COUNT;
             assignmentIndex++) {
            const ModelControlAssignment &assignment =
                model.controlAssignments[assignmentIndex];
            if (assignment.targetChannel != i ||
                assignment.inputSlot < 0 ||
                assignment.inputSlot >= RADIO_INPUT_SLOT_COUNT) continue;
            int32_t control = ChannelValueUtils_toSignedMeter(
                inputCrsf[assignment.inputSlot]);
            if (assignment.reversed) control = -control;
            if (assignment.action == MODEL_CONTROL_RATE_DIAL) {
                const uint8_t value = (uint8_t)constrain(
                    map(control, -1000, 1000, 0, 100), 0L, 100L);
                runtimeResponse.negativeRatePercent = value;
                runtimeResponse.positiveRatePercent = value;
            } else if (assignment.action == MODEL_CONTROL_EXPO_DIAL) {
                const int8_t value = (int8_t)constrain(
                    map(control, -1000, 1000, -100, 100), -100L, 100L);
                runtimeResponse.negativeExpoPercent = value;
                runtimeResponse.positiveExpoPercent = value;
            } else if (assignment.action == MODEL_CONTROL_SUBTRIM_DIAL) {
                const int8_t deltaTrim = (int8_t)constrain(
                    map(control, -1000, 1000, -25, 25), -25L, 25L);
                runtimeTrim = (int8_t)constrain((int)runtimeTrim + deltaTrim, -100, 100);
            }
        }
        outChannels[i] = ChannelManager_applyChannelConfigProfessional(
            baseValues[i],
            model.channels[i],
            runtimeResponse,
            runtimeTrim
        );
        const int8_t slot = RadioInputMap_sourceToSlot(
            model.channels[i].source
        );
        if (
            controlInhibited && slot >= 0 &&
            inputMap.inputs[slot].function == RADIO_INPUT_ARM_SWITCH
        ) {
            // An explicit arm output must remain physically low during the
            // interlock, regardless of endpoint, trim, or reverse settings.
            outChannels[i] = CRSF_CHANNEL_MIN;
        }
    }
}
