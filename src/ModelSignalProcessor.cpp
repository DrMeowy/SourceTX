#include "ModelSignalProcessor.h"

#include <string.h>

#include "ChannelValueUtils.h"
#include "Config.h"

namespace {

uint16_t steeringSpeedOutput = CRSF_CHANNEL_MID;
bool steeringSpeedInitialized = false;
uint32_t steeringSpeedLastUs = 0;
uint16_t throttleSpeedOutput = CRSF_CHANNEL_MID;
bool throttleSpeedInitialized = false;
uint32_t throttleSpeedLastUs = 0;
bool absWasEngaged = false;
uint32_t absEngagedAtMs = 0;
uint32_t absCycleStartedMs = 0;
bool punchEngaged = false;
uint32_t punchEngagedAtMs = 0;
bool cruiseBrakeCancelled = false;
bool thermalTemperatureLimitLatched = false;
bool thermalCurrentLimitLatched = false;
int32_t mixOutput[MODEL_MIX_COUNT] = {0};
bool mixInitialized[MODEL_MIX_COUNT] = {false};
uint32_t mixLastUs[MODEL_MIX_COUNT] = {0};
bool dynamicResetRequested = false;


}  // namespace

bool ModelSignalProcessor_configuresChannel(
    const ModelConfig &model,
    uint8_t channel
) {
    if (channel >= CRSF_CHANNEL_COUNT) return false;
    if (model.channels[channel].source != SRC_NONE) return true;

    for (uint8_t index = 0; index < MODEL_MIX_COUNT; index++) {
        const ModelMixConfig &mix = model.mixes[index];
        if (!mix.enabled || mix.destinationChannel != channel) continue;
        if (mix.weightPercent != 0 ||
            model.mixAdvanced[index].negativeWeightPercent != 0 ||
            model.mixAdvanced[index].positiveWeightPercent != 0 ||
            model.mixProfessional[index].offsetPercent != 0) {
            return true;
        }
    }

    if (model.fourWheelSteer.enabled &&
        (model.fourWheelSteer.frontChannel == channel ||
         model.fourWheelSteer.rearChannel == channel)) return true;
    if (model.dualEsc.enabled &&
        (model.dualEsc.primaryChannel == channel ||
         model.dualEsc.secondaryChannel == channel)) return true;
    if (model.gyroGain.enabled && model.gyroGain.outputChannel == channel) {
        return true;
    }
    if (model.brakeBias.enabled &&
        (model.brakeBias.frontChannel == channel ||
         model.brakeBias.rearChannel == channel)) return true;
    return (model.auxControl.winchEnabled &&
            model.auxControl.winchChannel == channel) ||
        (model.auxControl.lightsEnabled &&
         model.auxControl.lightsChannel == channel);
}

uint16_t ModelSignalProcessor_applyDriveProfile(
    uint16_t value,
    const DriveProfileSet &profiles,
    const uint8_t brakeRatePercent[DRIVE_PROFILE_COUNT],
    bool steering
) {
    const uint8_t active = profiles.activeProfile < DRIVE_PROFILE_COUNT
        ? profiles.activeProfile
        : 0;
    const DriveProfileConfig &profile = profiles.profiles[active];
    const int8_t expo = steering
        ? profile.steeringExpoPercent
        : profile.throttleExpoPercent;
    int32_t processed = ChannelValueUtils_applySignedExpo(
        ChannelValueUtils_toSignedMeter(value),
        expo
    );
    const uint8_t rate = constrain(
        (int)(steering
            ? profile.steeringRatePercent
            : (processed < 0
                ? brakeRatePercent[active]
                : profile.throttleRatePercent)),
        0,
        100
    );
    processed = processed * rate / 100;
    return ChannelValueUtils_fromSignedMeter(processed);
}

uint16_t ModelSignalProcessor_applySteeringSpeed(
    uint16_t steeringCrsf,
    const SteeringSpeedConfig &speed
) {
    const uint16_t target = constrain(
        steeringCrsf,
        CRSF_CHANNEL_MIN,
        CRSF_CHANNEL_MAX
    );
    const uint32_t nowUs = micros();
    if (!steeringSpeedInitialized || !speed.enabled) {
        steeringSpeedInitialized = true;
        steeringSpeedOutput = target;
        steeringSpeedLastUs = nowUs;
        return target;
    }

    const int32_t currentFromCenter =
        (int32_t)steeringSpeedOutput - CRSF_CHANNEL_MID;
    const int32_t targetFromCenter =
        (int32_t)target - CRSF_CHANNEL_MID;
    const bool oppositeSides =
        (currentFromCenter < 0 && targetFromCenter > 0) ||
        (currentFromCenter > 0 && targetFromCenter < 0);
    const bool returning =
        oppositeSides || abs(targetFromCenter) < abs(currentFromCenter);
    const uint8_t percent = constrain(
        returning ? speed.returnPercent : speed.turnPercent,
        1,
        100
    );
    if (percent >= 100) {
        steeringSpeedOutput = target;
        steeringSpeedLastUs = nowUs;
        return target;
    }

    // Lower percentages increase full-side travel time.
    const uint32_t travelMs = 20UL + (100UL - percent) * 10UL;
    uint32_t elapsedUs = nowUs - steeringSpeedLastUs;
    steeringSpeedLastUs = nowUs;
    // Cap long pauses to one normal control step.
    elapsedUs = constrain(elapsedUs, 1000UL, 20000UL);
    const uint32_t halfRange = CRSF_CHANNEL_MAX - CRSF_CHANNEL_MID;
    const uint16_t maximumStep = (uint16_t)max(
        1UL,
        (halfRange * elapsedUs + travelMs * 1000UL - 1UL) /
            (travelMs * 1000UL)
    );

    if (target > steeringSpeedOutput) {
        const uint32_t moved = (uint32_t)steeringSpeedOutput + maximumStep;
        steeringSpeedOutput = moved > target ? target : (uint16_t)moved;
    } else if (target < steeringSpeedOutput) {
        const int32_t moved = (int32_t)steeringSpeedOutput - maximumStep;
        steeringSpeedOutput = moved < target ? target : (uint16_t)moved;
    }
    return steeringSpeedOutput;
}

void ModelSignalProcessor_resetDynamicState() {
    steeringSpeedOutput = CRSF_CHANNEL_MID;
    steeringSpeedInitialized = false;
    steeringSpeedLastUs = 0;
    throttleSpeedOutput = CRSF_CHANNEL_MID;
    throttleSpeedInitialized = false;
    throttleSpeedLastUs = 0;
    absWasEngaged = false;
    absEngagedAtMs = 0;
    absCycleStartedMs = 0;
    punchEngaged = false;
    punchEngagedAtMs = 0;
    cruiseBrakeCancelled = false;
    thermalTemperatureLimitLatched = false;
    thermalCurrentLimitLatched = false;
    for (uint8_t index = 0; index < MODEL_MIX_COUNT; index++) {
        mixOutput[index] = 0;
        mixInitialized[index] = false;
        mixLastUs[index] = 0;
    }
}

void ModelSignalProcessor_requestDynamicReset() {
    __atomic_store_n(&dynamicResetRequested, true, __ATOMIC_RELEASE);
}

void ModelSignalProcessor_serviceDynamicReset() {
    if (__atomic_exchange_n(
            &dynamicResetRequested,
            false,
            __ATOMIC_ACQ_REL
        )) {
        ModelSignalProcessor_resetDynamicState();
    }
}

uint16_t ModelSignalProcessor_applyThrottleSpeed(
    uint16_t throttleCrsf,
    const ThrottleSpeedConfig &speed
) {
    const uint16_t target = constrain(
        throttleCrsf, CRSF_CHANNEL_MIN, CRSF_CHANNEL_MAX);
    const uint32_t nowUs = micros();
    if (!throttleSpeedInitialized || !speed.enabled) {
        throttleSpeedInitialized = true;
        throttleSpeedOutput = target;
        throttleSpeedLastUs = nowUs;
        return target;
    }
    const int32_t current = (int32_t)throttleSpeedOutput - CRSF_CHANNEL_MID;
    const int32_t requested = (int32_t)target - CRSF_CHANNEL_MID;
    const bool crossing =
        (current < 0 && requested > 0) || (current > 0 && requested < 0);
    const bool returning = crossing || abs(requested) < abs(current);
    const uint8_t percent = (uint8_t)constrain(
        (int)(returning ? speed.returnPercent : speed.accelerationPercent),
        1, 100);
    if (percent >= 100) {
        throttleSpeedOutput = target;
        throttleSpeedLastUs = nowUs;
        return target;
    }
    uint32_t elapsedUs = nowUs - throttleSpeedLastUs;
    throttleSpeedLastUs = nowUs;
    elapsedUs = constrain(elapsedUs, 1000UL, 20000UL);
    const uint32_t travelMs = 20UL + (100UL - percent) * 10UL;
    const uint32_t halfRange = CRSF_CHANNEL_MAX - CRSF_CHANNEL_MID;
    const uint16_t step = (uint16_t)max(
        1UL,
        (halfRange * elapsedUs + travelMs * 1000UL - 1UL) /
            (travelMs * 1000UL));
    if (target > throttleSpeedOutput) {
        const uint32_t moved = (uint32_t)throttleSpeedOutput + step;
        throttleSpeedOutput = moved > target ? target : (uint16_t)moved;
    } else if (target < throttleSpeedOutput) {
        const int32_t moved = (int32_t)throttleSpeedOutput - step;
        throttleSpeedOutput = moved < target ? target : (uint16_t)moved;
    }
    return throttleSpeedOutput;
}

uint16_t ModelSignalProcessor_applyThrottleCurve(
    uint16_t throttleCrsf,
    const ThrottleCurveConfig &curve
) {
    const int32_t input = ChannelValueUtils_toSignedMeter(throttleCrsf);
    if (input == 0) return CRSF_CHANNEL_MID;

    // Physical sides are resolved before channel reversal.
    const ThrottleCurveSideConfig &side =
        input > 0 ? curve.forward : curve.brakeReverse;
    if (!side.enabled) return throttleCrsf;

    const int32_t travel = input < 0 ? -input : input;
    int segment = travel / 250;
    if (segment < 0) segment = 0;
    if (segment > 3) segment = 3;
    const int32_t segmentStart = segment * 250;
    const int32_t fraction = travel - segmentStart;
    const int32_t low = constrain((int)side.points[segment], 0, 100) * 10;
    const int32_t high =
        constrain((int)side.points[segment + 1], 0, 100) * 10;
    const int32_t magnitude = low + ((high - low) * fraction) / 250;

    // Each graph is a conventional neutral-to-full-power line. Direction is
    // retained from the calibrated trigger side, so 0% output is neutral.
    return ChannelValueUtils_fromSignedMeter(input < 0 ? -magnitude : magnitude);
}

uint16_t ModelSignalProcessor_applyBrakeAbs(
    uint16_t shapedThrottleCrsf,
    uint16_t physicalThrottleCrsf,
    const BrakeAbsConfig &abs
) {
    return ModelSignalProcessor_applyBrakeAbsProfessional(
        shapedThrottleCrsf,
        physicalThrottleCrsf,
        CRSF_CHANNEL_MID,
        abs,
        BrakeAbsProfessionalConfig()
    );
}

uint16_t ModelSignalProcessor_applyBrakeAbsProfessional(
    uint16_t shapedThrottleCrsf,
    uint16_t physicalThrottleCrsf,
    uint16_t steeringCrsf,
    const BrakeAbsConfig &abs,
    const BrakeAbsProfessionalConfig &professional
) {
    const int32_t physicalBrake = -ChannelValueUtils_toSignedMeter(physicalThrottleCrsf);
    const uint8_t trigger = constrain((int)abs.triggerPercent, 5, 100);
    const bool engaged = abs.enabled &&
        physicalBrake >= (int32_t)trigger * 10 &&
        shapedThrottleCrsf < CRSF_CHANNEL_MID;
    if (!engaged) {
        absWasEngaged = false;
        absEngagedAtMs = 0;
        return shapedThrottleCrsf;
    }

    const uint32_t now = millis();
    if (!absWasEngaged) {
        absWasEngaged = true;
        absEngagedAtMs = now;
        absCycleStartedMs = now;
    }

    const uint16_t delayMs = constrain((int)professional.delayMs, 0, 2000);
    if (now - absEngagedAtMs < delayMs) return shapedThrottleCrsf;

    const uint8_t rateHz = constrain((int)abs.pulseRateHz, 2, 20);
    const uint32_t periodMs = 1000UL / rateHz;
    // Every braking event starts with applied brake. The former millis()
    // phase could begin with a release pulse, which felt inconsistent.
    const uint8_t duty = (uint8_t)constrain(
        (int)professional.dutyPercent, 5, 95);
    const uint32_t appliedMs = periodMs * duty / 100U;
    if (periodMs == 0 || (now - absCycleStartedMs) % periodMs < appliedMs) {
        return shapedThrottleCrsf;
    }

    const int32_t brake = -ChannelValueUtils_toSignedMeter(shapedThrottleCrsf);
    const int32_t steeringValue = ChannelValueUtils_toSignedMeter(steeringCrsf);
    const int32_t steeringMagnitude =
        steeringValue < 0 ? -steeringValue : steeringValue;
    const uint8_t steeringMix = (uint8_t)constrain(
        (int)professional.steeringMixPercent, 0, 100);
    const uint8_t release = (uint8_t)constrain(
        (int)abs.releasePercent -
            (int)(steeringMagnitude * steeringMix / 1000),
        0,
        100);
    const int32_t releasedBrake = brake * (100 - release) / 100;
    return ChannelValueUtils_fromSignedMeter(-releasedBrake);
}

void ModelSignalProcessor_applyMixes(
    uint16_t steeringCrsf,
    uint16_t throttleCrsf,
    const uint16_t inputCrsf[RADIO_INPUT_SLOT_COUNT],
    const ModelConfig &model,
    uint16_t channelBaseValues[CRSF_CHANNEL_COUNT]
) {
    if (channelBaseValues == nullptr) return;
    const int32_t steering = ChannelValueUtils_toSignedMeter(steeringCrsf);
    const int32_t throttle = ChannelValueUtils_toSignedMeter(throttleCrsf);
    uint16_t sourceSnapshot[CRSF_CHANNEL_COUNT];
    memcpy(sourceSnapshot, channelBaseValues, sizeof(sourceSnapshot));

    for (uint8_t index = 0; index < MODEL_MIX_COUNT; index++) {
        const ModelMixConfig &mix = model.mixes[index];
        if (
            !mix.enabled ||
            mix.destinationChannel >= CRSF_CHANNEL_COUNT
        ) {
            mixInitialized[index] = false;
            continue;
        }

        const ModelMixAdvancedConfig &advanced = model.mixAdvanced[index];
        if (advanced.conditionInputSlot >= 0) {
            if (inputCrsf == nullptr ||
                advanced.conditionInputSlot >= RADIO_INPUT_SLOT_COUNT ||
                ((ChannelValueUtils_toSignedMeter(inputCrsf[advanced.conditionInputSlot]) >= 500) ==
                    model.mixProfessional[index].conditionInverted)) {
                mixInitialized[index] = false;
                continue;
            }
        }

        int32_t source = steering;
        if (mix.source == MODEL_MIX_THROTTLE) {
            source = throttle;
        } else if (mix.source >= MODEL_MIX_CHANNEL_1 &&
            mix.source <= MODEL_MIX_CHANNEL_16) {
            source = ChannelValueUtils_toSignedMeter(sourceSnapshot[
                (uint8_t)mix.source - (uint8_t)MODEL_MIX_CHANNEL_1]);
        }
        int rate = source < 0
            ? advanced.negativeWeightPercent
            : advanced.positiveWeightPercent;
        // Zeroed directional rates use the symmetric mix weight.
        if (rate == 0 && advanced.negativeWeightPercent == 0 &&
            advanced.positiveWeightPercent == 0) {
            rate = mix.weightPercent;
        }
        if (rate == 0 &&
            model.mixProfessional[index].offsetPercent == 0) {
            mixInitialized[index] = false;
            continue;
        }
        int32_t contribution =
            (source * constrain(rate, -100, 100)) / 100;
        contribution += (int32_t)constrain(
            (int)model.mixProfessional[index].offsetPercent, -100, 100) * 10;
        contribution = constrain(contribution, -1000, 1000);
        const uint8_t speed = (uint8_t)constrain(
            (int)model.mixProfessional[index].speedPercent, 1, 100);
        const uint32_t nowUs = micros();
        if (!mixInitialized[index] || speed >= 100) {
            mixOutput[index] = contribution;
            mixInitialized[index] = true;
        } else {
            uint32_t elapsedUs = nowUs - mixLastUs[index];
            elapsedUs = constrain(elapsedUs, 1000UL, 20000UL);
            const uint32_t travelMs = 20UL + (100UL - speed) * 10UL;
            const int32_t step = (int32_t)max(
                1UL,
                (2000UL * elapsedUs + travelMs * 1000UL - 1UL) /
                    (travelMs * 1000UL));
            if (contribution > mixOutput[index]) {
                mixOutput[index] = min(contribution, mixOutput[index] + step);
            } else {
                mixOutput[index] = max(contribution, mixOutput[index] - step);
            }
        }
        mixLastUs[index] = nowUs;
        const int32_t base = ChannelValueUtils_toSignedMeter(
            channelBaseValues[mix.destinationChannel]
        );
        channelBaseValues[mix.destinationChannel] = ChannelValueUtils_fromSignedMeter(
            model.mixProfessional[index].mode == MODEL_MIX_REPLACE
                ? mixOutput[index]
                : constrain(base + mixOutput[index], -1000, 1000)
        );
    }
}

void ModelSignalProcessor_applyGyroGain(
    const GyroGainConfig &config,
    const uint16_t inputCrsf[RADIO_INPUT_SLOT_COUNT],
    uint16_t channelBaseValues[CRSF_CHANNEL_COUNT]
) {
    if (!config.enabled || channelBaseValues == nullptr ||
        config.outputChannel >= CRSF_CHANNEL_COUNT) return;
    int gain = constrain((int)config.fixedGainPercent, -100, 100);
    if (inputCrsf != nullptr && config.controlSlot >= 0 &&
        config.controlSlot < RADIO_INPUT_SLOT_COUNT) {
        int position = ChannelValueUtils_toSignedMeter(inputCrsf[config.controlSlot]);
        if (config.reversed) position = -position;
        const int minimum = constrain((int)config.minimumGainPercent, -100, 100);
        const int maximum = constrain((int)config.maximumGainPercent, -100, 100);
        gain = map(position, -1000, 1000, minimum, maximum);
    }
    channelBaseValues[config.outputChannel] = ChannelValueUtils_fromSignedMeter(gain * 10);
}


void ModelSignalProcessor_applyFourWheelSteer(
    uint16_t steeringCrsf,
    const FourWheelSteerConfig &config,
    uint16_t channelBaseValues[CRSF_CHANNEL_COUNT]
) {
    if (
        !config.enabled ||
        channelBaseValues == nullptr ||
        config.frontChannel >= CRSF_CHANNEL_COUNT ||
        config.rearChannel >= CRSF_CHANNEL_COUNT ||
        config.frontChannel == config.rearChannel
    ) {
        return;
    }

    const int32_t steering = ChannelValueUtils_toSignedMeter(steeringCrsf);
    const int32_t rear = steering * constrain(
        (int)config.rearRatePercent,
        0,
        100
    ) / 100;

    switch (config.mode) {
        case FOUR_WS_CRAB:
            channelBaseValues[config.frontChannel] = ChannelValueUtils_fromSignedMeter(steering);
            channelBaseValues[config.rearChannel] = ChannelValueUtils_fromSignedMeter(rear);
            break;
        case FOUR_WS_FRONT_ONLY:
            channelBaseValues[config.frontChannel] = ChannelValueUtils_fromSignedMeter(steering);
            channelBaseValues[config.rearChannel] = CRSF_CHANNEL_MID;
            break;
        case FOUR_WS_REAR_ONLY:
            channelBaseValues[config.frontChannel] = CRSF_CHANNEL_MID;
            channelBaseValues[config.rearChannel] = ChannelValueUtils_fromSignedMeter(rear);
            break;
        case FOUR_WS_COUNTER_PHASE:
        default:
            channelBaseValues[config.frontChannel] = ChannelValueUtils_fromSignedMeter(steering);
            channelBaseValues[config.rearChannel] = ChannelValueUtils_fromSignedMeter(-rear);
            break;
    }
}

void ModelSignalProcessor_applyDualEsc(
    uint16_t throttleCrsf,
    uint16_t steeringCrsf,
    const DualEscConfig &config,
    const uint16_t inputCrsf[RADIO_INPUT_SLOT_COUNT],
    uint16_t channelBaseValues[CRSF_CHANNEL_COUNT]
) {
    if (
        !config.enabled ||
        channelBaseValues == nullptr ||
        config.primaryChannel >= CRSF_CHANNEL_COUNT ||
        config.secondaryChannel >= CRSF_CHANNEL_COUNT ||
        config.primaryChannel == config.secondaryChannel
    ) {
        return;
    }

    const int32_t throttle = ChannelValueUtils_toSignedMeter(throttleCrsf);
    const int32_t steering = ChannelValueUtils_toSignedMeter(steeringCrsf);

    int32_t bias = constrain((int32_t)config.biasPercent, -100, 100);
    if (config.biasControlSlot >= 0 &&
        config.biasControlSlot < RADIO_INPUT_SLOT_COUNT &&
        inputCrsf != nullptr) {
        const int32_t potBias = ChannelValueUtils_toSignedMeter(inputCrsf[config.biasControlSlot]) / 10;
        bias = constrain(bias + potBias, -100, 100);
    }

    CrawlerDigMode digMode = DIG_MODE_4WD;
    if (config.digControlSlot >= 0 &&
        config.digControlSlot < RADIO_INPUT_SLOT_COUNT &&
        inputCrsf != nullptr) {
        const int32_t digVal = ChannelValueUtils_toSignedMeter(inputCrsf[config.digControlSlot]);
        if (digVal >= 350) digMode = DIG_MODE_FRONT_ONLY;
        else if (digVal <= -350) digMode = DIG_MODE_REAR_ONLY;
    }

    switch (config.mode) {
        case DUAL_ESC_MOA_CRAWLER: {
            int32_t frontRate = 100;
            int32_t rearRate = 100;
            if (bias < 0) {
                // Front bias: rear reduced
                rearRate = 100 + bias;
            } else if (bias > 0) {
                // Rear bias: front reduced
                frontRate = 100 - bias;
            }
            int32_t frontThrottle = (throttle * frontRate) / 100;
            int32_t rearThrottle = (throttle * rearRate) / 100;

            if (digMode == DIG_MODE_FRONT_ONLY) {
                rearThrottle = 0;  // ESC neutral (drag brake engaged)
            } else if (digMode == DIG_MODE_REAR_ONLY) {
                frontThrottle = 0;  // ESC neutral (drag brake engaged)
            }

            channelBaseValues[config.primaryChannel] = ChannelValueUtils_fromSignedMeter(frontThrottle);
            channelBaseValues[config.secondaryChannel] = ChannelValueUtils_fromSignedMeter(rearThrottle);
            break;
        }

        case DUAL_ESC_TANK_SKID_STEER: {
            const int32_t gain = constrain((int32_t)config.diffThrustGainPercent, 0, 100);
            const int32_t steerMix = (steering * gain) / 100;
            const int32_t left = constrain(throttle + steerMix, -1000, 1000);
            const int32_t right = constrain(throttle - steerMix, -1000, 1000);
            channelBaseValues[config.primaryChannel] = ChannelValueUtils_fromSignedMeter(left);
            channelBaseValues[config.secondaryChannel] = ChannelValueUtils_fromSignedMeter(right);
            break;
        }

        case DUAL_ESC_BOAT_DIFF_THRUST: {
            const int32_t gain = constrain((int32_t)config.diffThrustGainPercent, 0, 100);
            int32_t left = throttle;
            int32_t right = throttle;
            if (throttle >= 0) {
                const int32_t steerMix = (steering * gain) / 100;
                if (steerMix > 0) {
                    // Steer Right -> slow down right prop
                    right = (throttle * (100 - steerMix / 10)) / 100;
                } else if (steerMix < 0) {
                    // Steer Left -> slow down left prop
                    left = (throttle * (100 - (-steerMix) / 10)) / 100;
                }
            }
            channelBaseValues[config.primaryChannel] = ChannelValueUtils_fromSignedMeter(left);
            channelBaseValues[config.secondaryChannel] = ChannelValueUtils_fromSignedMeter(right);
            break;
        }

        case DUAL_ESC_SYNC_TWIN:
        default:
            channelBaseValues[config.primaryChannel] = ChannelValueUtils_fromSignedMeter(throttle);
            channelBaseValues[config.secondaryChannel] = ChannelValueUtils_fromSignedMeter(throttle);
            break;
    }
}

uint16_t ModelSignalProcessor_applyThrottlePunch(
    uint16_t throttleCrsf,
    const ThrottlePunchConfig &config
) {
    if (!config.enabled || config.punchPercent == 0) {
        punchEngaged = false;
        return throttleCrsf;
    }

    const int32_t throttle = ChannelValueUtils_toSignedMeter(throttleCrsf);
    if (throttle <= 0) {
        punchEngaged = false;
        return throttleCrsf;
    }

    const int32_t threshold =
        (int32_t)constrain((int)config.triggerThresholdPercent, 1, 50) * 10;
    if (throttle < threshold) {
        punchEngaged = false;
        return throttleCrsf;
    }

    const uint32_t now = millis();
    if (!punchEngaged) {
        punchEngaged = true;
        punchEngagedAtMs = now;
    }

    const int32_t punch = (int32_t)constrain((int)config.punchPercent, 0, 100) * 10;
    const int32_t span = 1000 - threshold;
    if (span <= 0) return throttleCrsf;

    // Punch can raise a throttle request but cannot reduce it.
    const int32_t mappedBoost = punch +
        ((throttle - threshold) * (1000 - punch)) / span;
    const int32_t fullBoost = max(throttle, mappedBoost);
    int32_t boosted = fullBoost;
    if (config.durationMs > 0) {
        const uint32_t elapsed = now - punchEngagedAtMs;
        if (elapsed >= config.durationMs) return throttleCrsf;
        const int32_t boostAmount = fullBoost - throttle;
        boosted = throttle + (boostAmount *
            (int32_t)(config.durationMs - elapsed)) / config.durationMs;
    }

    const uint16_t transformed = ChannelValueUtils_fromSignedMeter(constrain(boosted, 0, 1000));
    // Rounding must not reduce the driver's request.
    return max(throttleCrsf, transformed);
}

uint16_t ModelSignalProcessor_applyIdleUpAndCut(
    uint16_t throttleCrsf,
    const IdleUpConfig &idleUp,
    const EngineCutConfig &engineCut,
    const uint16_t inputCrsf[RADIO_INPUT_SLOT_COUNT]
) {
    if (engineCut.enabled && engineCut.controlSlot >= 0 &&
        engineCut.controlSlot < RADIO_INPUT_SLOT_COUNT && inputCrsf != nullptr) {
        if (inputCrsf[engineCut.controlSlot] > CRSF_CHANNEL_MID) {
            const int32_t cutPos =
                constrain((int32_t)engineCut.cutPositionPercent, -100, 0) * 10;
            return ChannelValueUtils_fromSignedMeter(cutPos);
        }
    }

    if (idleUp.enabled && idleUp.controlSlot >= 0 &&
        idleUp.controlSlot < RADIO_INPUT_SLOT_COUNT && inputCrsf != nullptr) {
        if (inputCrsf[idleUp.controlSlot] > CRSF_CHANNEL_MID) {
            const int32_t throttle = ChannelValueUtils_toSignedMeter(throttleCrsf);
            if (throttle >= 0) {
                const int32_t idleOffset =
                    constrain((int32_t)idleUp.offsetPercent, 0, 50) * 10;
                const int32_t boosted = idleOffset +
                    (throttle * (1000 - idleOffset)) / 1000;
                return ChannelValueUtils_fromSignedMeter(constrain(boosted, 0, 1000));
            }
        }
    }

    return throttleCrsf;
}
uint16_t ModelSignalProcessor_applyDragBrake(
    uint16_t throttleCrsf,
    const NeutralDragBrakeConfig &config
) {
    if (!config.enabled || config.brakePercent == 0) {
        return throttleCrsf;
    }

    const int32_t throttle = ChannelValueUtils_toSignedMeter(throttleCrsf);
    if (throttle == 0) {
        const int32_t dragBrake =
            -(int32_t)constrain((int)config.brakePercent, 0, 100) * 10;
        return ChannelValueUtils_fromSignedMeter(dragBrake);
    }

    return throttleCrsf;
}

uint16_t ModelSignalProcessor_applySpeedSteering(
    uint16_t steeringCrsf,
    const SpeedSteeringConfig &config,
    uint16_t currentSpeedKmH,
    bool speedValid
) {
    if (!config.enabled || !speedValid) {
        return steeringCrsf;
    }

    const int32_t start = config.startSpeedKmH;
    const int32_t maxSpeed = config.maxSpeedKmH;
    if (maxSpeed <= start || currentSpeedKmH <= start) {
        return steeringCrsf;
    }

    const int32_t speed = constrain((int32_t)currentSpeedKmH, start, maxSpeed);
    const int32_t minRate = constrain((int32_t)config.minRatePercent, 10, 100);
    const int32_t rate = 100 -
        ((speed - start) * (100 - minRate)) / (maxSpeed - start);

    const int32_t steer = ChannelValueUtils_toSignedMeter(steeringCrsf);
    const int32_t scaled = (steer * rate) / 100;

    return ChannelValueUtils_fromSignedMeter(constrain(scaled, -1000, 1000));
}

void ModelSignalProcessor_applyBrakeBias(
    uint16_t throttleCrsf,
    uint16_t steeringCrsf,
    const BrakeBiasConfig &config,
    uint16_t channelBaseValues[CRSF_CHANNEL_COUNT]
) {
    if (!config.enabled) return;
    if (config.frontChannel >= CRSF_CHANNEL_COUNT ||
        config.rearChannel >= CRSF_CHANNEL_COUNT ||
        config.frontChannel == config.rearChannel) {
        return;
    }

    const int32_t throttle = ChannelValueUtils_toSignedMeter(throttleCrsf);
    if (throttle >= 0) {
        channelBaseValues[config.frontChannel] = CRSF_CHANNEL_MID;
        channelBaseValues[config.rearChannel] = CRSF_CHANNEL_MID;
        return;
    }

    const int32_t totalBrake = -throttle;
    const int32_t balance = constrain((int32_t)config.balancePercent, -100, 100);

    int32_t front = totalBrake;
    int32_t rear = totalBrake;

    if (balance < 0) {
        // More front bias -> reduce rear
        rear = (totalBrake * (100 - (-balance))) / 100;
    } else if (balance > 0) {
        // More rear bias -> reduce front
        front = (totalBrake * (100 - balance)) / 100;
    }

    const int32_t steer = abs(ChannelValueUtils_toSignedMeter(steeringCrsf));
    const int32_t releaseGain = constrain((int32_t)config.cornerReleasePercent, 0, 100);
    if (releaseGain > 0 && steer > 50) {
        const int32_t atten = (steer * releaseGain) / 1000;
    // Corner release reduces rear-axle braking; individual wheels are not addressable.
        rear = (rear * (100 - atten)) / 100;
    }

    channelBaseValues[config.frontChannel] =
        ChannelValueUtils_fromSignedMeter(constrain(front, 0, 1000));
    channelBaseValues[config.rearChannel] =
        ChannelValueUtils_fromSignedMeter(constrain(rear, 0, 1000));
}

void ModelSignalProcessor_applyAuxControls(
    const AuxControlConfig &config,
    const uint16_t inputCrsf[RADIO_INPUT_SLOT_COUNT],
    uint16_t channelBaseValues[CRSF_CHANNEL_COUNT]
) {
    if (config.winchEnabled && config.winchChannel < CRSF_CHANNEL_COUNT) {
        if (config.winchControlSlot >= 0 &&
            config.winchControlSlot < RADIO_INPUT_SLOT_COUNT &&
            inputCrsf != nullptr) {
            const int32_t input = ChannelValueUtils_toSignedMeter(
                inputCrsf[config.winchControlSlot]);
            const uint8_t speed = input < 0
                ? config.winchSpeed1Percent
                : config.winchSpeed2Percent;
            const int32_t output = input * constrain((int)speed, 0, 100) / 100;
            channelBaseValues[config.winchChannel] =
                ChannelValueUtils_fromSignedMeter(output);
        }
    }
    if (config.lightsEnabled && config.lightsChannel < CRSF_CHANNEL_COUNT) {
        if (config.lightsControlSlot >= 0 &&
            config.lightsControlSlot < RADIO_INPUT_SLOT_COUNT &&
            inputCrsf != nullptr) {
            channelBaseValues[config.lightsChannel] =
                inputCrsf[config.lightsControlSlot];
        }
    }
}

uint16_t ModelSignalProcessor_applyCruiseControl(
    uint16_t throttleCrsf,
    const CruiseControlConfig &config,
    const uint16_t inputCrsf[RADIO_INPUT_SLOT_COUNT]
) {
    if (!config.enabled || config.controlSlot < 0 ||
        config.controlSlot >= RADIO_INPUT_SLOT_COUNT ||
        inputCrsf == nullptr) {
        cruiseBrakeCancelled = false;
        return throttleCrsf;
    }

    const bool commanded =
        inputCrsf[config.controlSlot] > (CRSF_CHANNEL_MID + 100);
    if (!commanded) {
        // The operator must cycle the assigned control off before a
        // brake-cancelled cruise command can be armed again.
        cruiseBrakeCancelled = false;
        return throttleCrsf;
    }

    // Brake/reverse authority always wins. When cancel-on-brake is enabled,
    // latch cancellation until the assigned cruise control is released.
    if (throttleCrsf < CRSF_CHANNEL_MID) {
        if (config.cancelOnBrake) cruiseBrakeCancelled = true;
        return throttleCrsf;
    }
    if (cruiseBrakeCancelled) return throttleCrsf;

    const uint32_t pct = constrain((uint32_t)config.targetPercent, 1UL, 100UL);
    const int32_t targetCrsf = (int32_t)CRSF_CHANNEL_MID +
        ((int32_t)(CRSF_CHANNEL_MAX - CRSF_CHANNEL_MID) *
            (int32_t)pct) / 100;
    // Allow manual forward throttle override without disengaging.
    if (throttleCrsf > (uint16_t)targetCrsf) {
        return throttleCrsf;
    }
    return (uint16_t)targetCrsf;
}

uint16_t ModelSignalProcessor_applyThermalProtection(
    uint16_t throttleCrsf,
    const ThermalProtectionConfig &config,
    int16_t escTempC,
    int16_t motorTempC,
    uint16_t currentAmps,
    bool temperatureValid,
    bool currentValid
) {
    if (!config.enabled) {
        thermalTemperatureLimitLatched = false;
        thermalCurrentLimitLatched = false;
        return throttleCrsf;
    }

    // Forward throttle only: never restrict braking or reverse authority
    if (throttleCrsf <= CRSF_CHANNEL_MID) {
        return throttleCrsf;
    }

    if (config.limitTempC == 0) {
        thermalTemperatureLimitLatched = false;
    } else if (temperatureValid) {
        int16_t maxTemp = -1;
        if (escTempC > maxTemp) maxTemp = escTempC;
        if (motorTempC > maxTemp) maxTemp = motorTempC;
        thermalTemperatureLimitLatched =
            maxTemp >= (int16_t)config.limitTempC;
    }
    if (config.maxCurrentAmps == 0) {
        thermalCurrentLimitLatched = false;
    } else if (currentValid) {
        thermalCurrentLimitLatched = currentAmps >= config.maxCurrentAmps;
    }

    // Retain limiting through telemetry loss to prevent a throttle surge.
    if (thermalTemperatureLimitLatched || thermalCurrentLimitLatched) {
        const uint32_t limpPct = config.limpThrottlePercent > 100 ? 100 : config.limpThrottlePercent;
        const int32_t maxAllowedCrsf = (int32_t)CRSF_CHANNEL_MID +
            ((int32_t)(CRSF_CHANNEL_MAX - CRSF_CHANNEL_MID) * (int32_t)limpPct) / 100;
        if (throttleCrsf > (uint16_t)maxAllowedCrsf) {
            return (uint16_t)maxAllowedCrsf;
        }
    }

    return throttleCrsf;
}
