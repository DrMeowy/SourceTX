#include "ModelSignalProcessor.h"

#include "Config.h"

namespace {

uint16_t steeringSpeedOutput = CRSF_CHANNEL_MID;
bool steeringSpeedInitialized = false;

int32_t normalize(uint16_t value) {
    value = constrain(value, CRSF_CHANNEL_MIN, CRSF_CHANNEL_MAX);
    if (value >= CRSF_CHANNEL_MID) {
        return map(value, CRSF_CHANNEL_MID, CRSF_CHANNEL_MAX, 0, 1000);
    }
    return map(value, CRSF_CHANNEL_MIN, CRSF_CHANNEL_MID, -1000, 0);
}

uint16_t denormalize(int32_t value) {
    value = constrain(value, -1000, 1000);
    if (value >= 0) {
        return constrain(
            map(value, 0, 1000, CRSF_CHANNEL_MID, CRSF_CHANNEL_MAX),
            CRSF_CHANNEL_MID,
            CRSF_CHANNEL_MAX
        );
    }
    return constrain(
        map(value, -1000, 0, CRSF_CHANNEL_MIN, CRSF_CHANNEL_MID),
        CRSF_CHANNEL_MIN,
        CRSF_CHANNEL_MID
    );
}

int32_t roundDivide(int64_t numerator, int64_t denominator) {
    if (numerator >= 0) {
        return (int32_t)((numerator + denominator / 2) / denominator);
    }
    return (int32_t)(-((-numerator + denominator / 2) / denominator));
}

int32_t applySignedExpo(int32_t value, int8_t percent) {
    const int32_t expo = constrain((int)percent, -100, 100);
    if (expo == 0) return value;
    const int64_t x = constrain(value, -1000, 1000);
    const int64_t cubic = x * x * x;
    const int32_t scaledCubic = roundDivide(cubic, 1000LL * 1000LL);
    return roundDivide(
        x * (100 - expo) + (int64_t)scaledCubic * expo,
        100
    );
}

}  // namespace

uint16_t ModelSignalProcessor_applyDriveProfile(
    uint16_t value,
    const DriveProfileSet &profiles,
    bool steering
) {
    const uint8_t active = profiles.activeProfile < DRIVE_PROFILE_COUNT
        ? profiles.activeProfile
        : 0;
    const DriveProfileConfig &profile = profiles.profiles[active];
    const uint8_t rate = constrain(
        (int)(steering
            ? profile.steeringRatePercent
            : profile.throttleRatePercent),
        0,
        100
    );
    const int8_t expo = steering
        ? profile.steeringExpoPercent
        : profile.throttleExpoPercent;
    int32_t processed = applySignedExpo(normalize(value), expo);
    processed = processed * rate / 100;
    return denormalize(processed);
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
    if (!steeringSpeedInitialized || !speed.enabled) {
        steeringSpeedInitialized = true;
        steeringSpeedOutput = target;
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
        return target;
    }

    // Percentage maps to full-side travel time. 99% is nearly direct;
    // progressively lower values provide the controlled steering motion used
    // by surface radios without introducing floating point into core 0.
    const uint32_t travelMs = 20UL + (100UL - percent) * 10UL;
    const uint32_t halfRange = CRSF_CHANNEL_MAX - CRSF_CHANNEL_MID;
    const uint16_t maximumStep = (uint16_t)max(
        1UL,
        (halfRange * CRSF_SEND_PERIOD_MS + travelMs - 1UL) / travelMs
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

uint16_t ModelSignalProcessor_applyThrottleCurve(
    uint16_t throttleCrsf,
    const ThrottleCurveConfig &curve
) {
    const int32_t input = normalize(throttleCrsf);
    if (input == 0) return CRSF_CHANNEL_MID;

    // AxisCalibration_toCrsf establishes the physical sides before this
    // stage: calibrated center-to-maximum is forward (positive), while
    // center-to-minimum is brake/reverse (negative). Channel reversal is
    // intentionally applied later and therefore cannot swap these editors.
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
    return denormalize(input < 0 ? -magnitude : magnitude);
}

uint16_t ModelSignalProcessor_applyBrakeAbs(
    uint16_t throttleCrsf,
    const BrakeAbsConfig &abs
) {
    if (!abs.enabled || throttleCrsf >= CRSF_CHANNEL_MID) return throttleCrsf;

    const int32_t brake = -normalize(throttleCrsf);
    const uint8_t trigger = constrain((int)abs.triggerPercent, 5, 100);
    if (brake < (int32_t)trigger * 10) return throttleCrsf;

    const uint8_t rateHz = constrain((int)abs.pulseRateHz, 2, 20);
    const uint32_t periodMs = 1000UL / rateHz;
    if (periodMs == 0 || millis() % periodMs < periodMs / 2) {
        return throttleCrsf;
    }

    const uint8_t release = constrain((int)abs.releasePercent, 0, 100);
    const int32_t releasedBrake = brake * (100 - release) / 100;
    return denormalize(-releasedBrake);
}

void ModelSignalProcessor_applyMixes(
    uint16_t steeringCrsf,
    uint16_t throttleCrsf,
    const ModelConfig &model,
    uint16_t channelBaseValues[CRSF_CHANNEL_COUNT]
) {
    if (channelBaseValues == nullptr) return;
    const int32_t steering = normalize(steeringCrsf);
    const int32_t throttle = normalize(throttleCrsf);

    for (uint8_t index = 0; index < MODEL_MIX_COUNT; index++) {
        const ModelMixConfig &mix = model.mixes[index];
        if (
            !mix.enabled ||
            mix.destinationChannel >= CRSF_CHANNEL_COUNT ||
            mix.weightPercent == 0
        ) {
            continue;
        }

        const int32_t source = mix.source == MODEL_MIX_THROTTLE
            ? throttle
            : steering;
        const int32_t contribution =
            (source * constrain((int)mix.weightPercent, -100, 100)) / 100;
        const int32_t base = normalize(
            channelBaseValues[mix.destinationChannel]
        );
        channelBaseValues[mix.destinationChannel] = denormalize(
            constrain(base + contribution, -1000, 1000)
        );
    }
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

    const int32_t steering = normalize(steeringCrsf);
    const int32_t rear = steering * constrain(
        (int)config.rearRatePercent,
        0,
        100
    ) / 100;

    switch (config.mode) {
        case FOUR_WS_CRAB:
            channelBaseValues[config.frontChannel] = denormalize(steering);
            channelBaseValues[config.rearChannel] = denormalize(rear);
            break;
        case FOUR_WS_FRONT_ONLY:
            channelBaseValues[config.frontChannel] = denormalize(steering);
            channelBaseValues[config.rearChannel] = CRSF_CHANNEL_MID;
            break;
        case FOUR_WS_REAR_ONLY:
            channelBaseValues[config.frontChannel] = CRSF_CHANNEL_MID;
            channelBaseValues[config.rearChannel] = denormalize(rear);
            break;
        case FOUR_WS_COUNTER_PHASE:
        default:
            channelBaseValues[config.frontChannel] = denormalize(steering);
            channelBaseValues[config.rearChannel] = denormalize(-rear);
            break;
    }
}
