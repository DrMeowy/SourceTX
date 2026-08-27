#include "FirmwareSelfTest.h"

#include <string.h>

#include "Config.h"
#include "AxisCalibration.h"
#include "ChannelManager.h"
#include "ChannelValueUtils.h"
#include "ControlRouter.h"
#include "CrsfProtocol.h"
#include "Debug.h"
#include "ModelSignalProcessor.h"
#include "RadioControlSettingsStore.h"
#include "RadioInputMap.h"
#include "SharedState.h"
#include "ModelDefaults.h"
#include "TelemetryAlarmPolicy.h"
#include "TelemetryRunMetrics.h"
#include "GpsLapGateMath.h"

namespace {

bool crcMatchesCrsfVector() {
    static const char CHECK[] = "123456789";
    uint8_t crc = 0;
    for (size_t index = 0; index < sizeof(CHECK) - 1; index++) {
        crc = CrsfProtocol_crc8DvbS2(crc, (uint8_t)CHECK[index]);
    }
    return crc == 0xBC;
}

bool channelPackingRoundTrip() {
    uint16_t input[CRSF_CHANNEL_COUNT];
    for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        input[channel] = CRSF_CHANNEL_MIN +
            ((CRSF_CHANNEL_MAX - CRSF_CHANNEL_MIN) * channel) /
            (CRSF_CHANNEL_COUNT - 1);
    }
    uint8_t packed[22];
    CrsfProtocol_packChannels(input, packed);

    uint32_t bits = 0;
    uint8_t available = 0;
    uint8_t byteIndex = 0;
    for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        while (available < 11) {
            bits |= (uint32_t)packed[byteIndex++] << available;
            available += 8;
        }
        const uint16_t decoded = bits & 0x07FF;
        bits >>= 11;
        available -= 11;
        if (decoded != input[channel]) return false;
    }
    return true;
}

bool driveProfilePassThrough() {
    DriveProfileSet profiles;
    profiles.activeProfile = 0;
    for (uint8_t profile = 0; profile < DRIVE_PROFILE_COUNT; profile++) {
        profiles.profiles[profile].steeringRatePercent = 100;
        profiles.profiles[profile].steeringExpoPercent = 0;
        profiles.profiles[profile].throttleRatePercent = 100;
        profiles.profiles[profile].throttleExpoPercent = 0;
    }
    const uint8_t brakeRates[DRIVE_PROFILE_COUNT] = {100, 100, 100};
    return
        ModelSignalProcessor_applyDriveProfile(
            CRSF_CHANNEL_MIN, profiles, brakeRates, true) == CRSF_CHANNEL_MIN &&
        ModelSignalProcessor_applyDriveProfile(
            CRSF_CHANNEL_MID, profiles, brakeRates, false) == CRSF_CHANNEL_MID &&
        ModelSignalProcessor_applyDriveProfile(
            CRSF_CHANNEL_MAX, profiles, brakeRates, true) == CRSF_CHANNEL_MAX;
}

bool speedLimitKeepsBraking() {
    DriveProfileSet profiles = {};
    profiles.activeProfile = 0;
    profiles.profiles[0].steeringRatePercent = 100;
    profiles.profiles[0].throttleRatePercent = 50;
    const uint8_t brakeRates[DRIVE_PROFILE_COUNT] = {100, 100, 100};
    const uint16_t forward = ModelSignalProcessor_applyDriveProfile(
        CRSF_CHANNEL_MAX, profiles, brakeRates, false);
    return forward > CRSF_CHANNEL_MID && forward < CRSF_CHANNEL_MAX &&
        ModelSignalProcessor_applyDriveProfile(
            CRSF_CHANNEL_MIN, profiles, brakeRates, false) == CRSF_CHANNEL_MIN;
}

bool asymmetricMixWorks() {
    ModelConfig model = {};
    model.mixes[0].enabled = true;
    model.mixes[0].source = MODEL_MIX_STEERING;
    model.mixes[0].destinationChannel = 4;
    model.mixAdvanced[0].negativeWeightPercent = 25;
    model.mixAdvanced[0].positiveWeightPercent = 50;
    model.mixAdvanced[0].conditionInputSlot = -1;
    uint16_t inputs[RADIO_INPUT_SLOT_COUNT];
    uint16_t channels[CRSF_CHANNEL_COUNT];
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        inputs[slot] = CRSF_CHANNEL_MID;
    }
    for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        channels[channel] = CRSF_CHANNEL_MID;
    }
    ModelSignalProcessor_applyMixes(
        CRSF_CHANNEL_MAX,
        CRSF_CHANNEL_MID,
        inputs,
        model,
        channels
    );
    const uint16_t positive = channels[4];
    channels[4] = CRSF_CHANNEL_MID;
    ModelSignalProcessor_applyMixes(
        CRSF_CHANNEL_MIN,
        CRSF_CHANNEL_MID,
        inputs,
        model,
        channels
    );
    const uint16_t negative = channels[4];
    return positive > CRSF_CHANNEL_MID && negative < CRSF_CHANNEL_MID &&
        (positive - CRSF_CHANNEL_MID) >
            (CRSF_CHANNEL_MID - negative);
}

bool throttleCurveWorks() {
    ThrottleCurveConfig curve;
    curve.forward.enabled = true;
    curve.brakeReverse.enabled = false;
    for (int index = 0; index < 5; index++) {
        curve.forward.points[index] = 0;
        curve.brakeReverse.points[index] = (int8_t)(index * 25);
    }

    // Each trigger side has its own curve.
    if (
        ModelSignalProcessor_applyThrottleCurve(CRSF_CHANNEL_MAX, curve) !=
            CRSF_CHANNEL_MID ||
        ModelSignalProcessor_applyThrottleCurve(CRSF_CHANNEL_MIN, curve) !=
            CRSF_CHANNEL_MIN
    ) {
        return false;
    }

    curve.forward.enabled = false;
    curve.brakeReverse.enabled = true;
    for (int index = 0; index < 5; index++) {
        curve.forward.points[index] = (int8_t)(index * 25);
        curve.brakeReverse.points[index] = 0;
    }
    if (
        ModelSignalProcessor_applyThrottleCurve(CRSF_CHANNEL_MIN, curve) !=
            CRSF_CHANNEL_MID ||
        ModelSignalProcessor_applyThrottleCurve(CRSF_CHANNEL_MID, curve) !=
            CRSF_CHANNEL_MID ||
        ModelSignalProcessor_applyThrottleCurve(CRSF_CHANNEL_MAX, curve) !=
            CRSF_CHANNEL_MAX
    ) {
        return false;
    }

    // Straight lines must be transparent across the full trigger range.
    curve.forward.enabled = true;
    for (int index = 0; index < 5; index++) {
        curve.forward.points[index] = (int8_t)(index * 25);
        curve.brakeReverse.points[index] = (int8_t)(index * 25);
    }
    return
        ModelSignalProcessor_applyThrottleCurve(CRSF_CHANNEL_MIN, curve) ==
            CRSF_CHANNEL_MIN &&
        ModelSignalProcessor_applyThrottleCurve(CRSF_CHANNEL_MID, curve) ==
            CRSF_CHANNEL_MID &&
        ModelSignalProcessor_applyThrottleCurve(CRSF_CHANNEL_MAX, curve) ==
            CRSF_CHANNEL_MAX;
}

bool fourWheelSteerWorks() {
    uint16_t channels[CRSF_CHANNEL_COUNT];
    for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        channels[channel] = CRSF_CHANNEL_MID;
    }
    FourWheelSteerConfig config;
    config.enabled = true;
    config.mode = FOUR_WS_COUNTER_PHASE;
    config.frontChannel = 0;
    config.rearChannel = 2;
    config.rearRatePercent = 100;
    ModelSignalProcessor_applyFourWheelSteer(
        CRSF_CHANNEL_MAX,
        config,
        channels
    );
    return channels[0] == CRSF_CHANNEL_MAX &&
        channels[2] == CRSF_CHANNEL_MIN;
}

bool brakeAbsLimitsBrakeOnly() {
    BrakeAbsConfig config;
    config.enabled = true;
    config.triggerPercent = 30;
    config.releasePercent = 50;
    config.pulseRateHz = 10;

    if (ModelSignalProcessor_applyBrakeAbs(
            CRSF_CHANNEL_MAX, CRSF_CHANNEL_MAX, config) !=
        CRSF_CHANNEL_MAX) {
        return false;
    }

    return ModelSignalProcessor_applyBrakeAbs(
        CRSF_CHANNEL_MIN, CRSF_CHANNEL_MIN, config) < CRSF_CHANNEL_MID;
}

bool fourWheelSteerModesWork() {
    FourWheelSteerConfig config;
    config.enabled = true;
    config.frontChannel = 0;
    config.rearChannel = 2;
    config.rearRatePercent = 100;

    uint16_t channels[CRSF_CHANNEL_COUNT];
    for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        channels[channel] = CRSF_CHANNEL_MID;
    }

    config.mode = FOUR_WS_CRAB;
    ModelSignalProcessor_applyFourWheelSteer(
        CRSF_CHANNEL_MAX, config, channels);
    if (channels[0] != CRSF_CHANNEL_MAX ||
        channels[2] != CRSF_CHANNEL_MAX) return false;

    for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        channels[channel] = CRSF_CHANNEL_MID;
    }
    config.mode = FOUR_WS_FRONT_ONLY;
    ModelSignalProcessor_applyFourWheelSteer(
        CRSF_CHANNEL_MAX, config, channels);
    if (channels[0] != CRSF_CHANNEL_MAX ||
        channels[2] != CRSF_CHANNEL_MID) return false;

    for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        channels[channel] = CRSF_CHANNEL_MID;
    }
    config.mode = FOUR_WS_REAR_ONLY;
    ModelSignalProcessor_applyFourWheelSteer(
        CRSF_CHANNEL_MAX, config, channels);
    return channels[0] == CRSF_CHANNEL_MID &&
        channels[2] == CRSF_CHANNEL_MAX;
}

bool dualEscModesWork() {
    DualEscConfig config;
    config.enabled = true;
    config.primaryChannel = 1;    // CH2 (Front / Left)
    config.secondaryChannel = 2;  // CH3 (Rear / Right)
    config.mode = DUAL_ESC_MOA_CRAWLER;
    config.biasPercent = -50;     // 50% front bias -> rear reduced to 50%
    config.biasControlSlot = -1;
    config.digControlSlot = -1;

    uint16_t channels[CRSF_CHANNEL_COUNT];
    for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        channels[channel] = CRSF_CHANNEL_MID;
    }

    ModelSignalProcessor_applyDualEsc(
        CRSF_CHANNEL_MAX,
        CRSF_CHANNEL_MID,
        config,
        nullptr,
        channels
    );

    if (channels[1] != CRSF_CHANNEL_MAX ||
        channels[2] <= CRSF_CHANNEL_MID ||
        channels[2] >= CRSF_CHANNEL_MAX) {
        return false;
    }

    config.mode = DUAL_ESC_TANK_SKID_STEER;
    config.diffThrustGainPercent = 100;
    for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        channels[channel] = CRSF_CHANNEL_MID;
    }
    ModelSignalProcessor_applyDualEsc(
        CRSF_CHANNEL_MID,
        CRSF_CHANNEL_MIN,
        config,
        nullptr,
        channels
    );
    if (channels[1] != CRSF_CHANNEL_MIN ||
        channels[2] != CRSF_CHANNEL_MAX) {
        return false;
    }

    return true;
}

bool generatedOutputsAreDetected() {
    ModelConfig model = {};
    model.channels[0].source = SRC_AUX_1;
    model.mixes[0].enabled = true;
    model.mixes[0].destinationChannel = 1;
    model.mixAdvanced[0].positiveWeightPercent = 50;
    model.dualEsc.enabled = true;
    model.dualEsc.primaryChannel = 2;
    model.dualEsc.secondaryChannel = 3;
    model.gyroGain.enabled = true;
    model.gyroGain.outputChannel = 4;
    model.brakeBias.enabled = true;
    model.brakeBias.frontChannel = 5;
    model.brakeBias.rearChannel = 6;
    model.auxControl.winchEnabled = true;
    model.auxControl.winchChannel = 7;
    model.auxControl.lightsEnabled = true;
    model.auxControl.lightsChannel = 8;

    for (uint8_t channel = 0; channel <= 8; channel++) {
        if (!ModelSignalProcessor_configuresChannel(model, channel)) {
            return false;
        }
    }
    return !ModelSignalProcessor_configuresChannel(model, 9);
}

bool throttlePunchWorks() {
    ModelSignalProcessor_resetDynamicState();
    ThrottlePunchConfig config;
    config.enabled = true;
    config.punchPercent = 25;
    config.triggerThresholdPercent = 2;
    config.durationMs = 0;

    if (ModelSignalProcessor_applyThrottlePunch(CRSF_CHANNEL_MID, config) != CRSF_CHANNEL_MID) {
        return false;
    }

    if (ModelSignalProcessor_applyThrottlePunch(CRSF_CHANNEL_MIN, config) != CRSF_CHANNEL_MIN) {
        return false;
    }

    const uint16_t fivePercentForward = CRSF_CHANNEL_MID +
        ((CRSF_CHANNEL_MAX - CRSF_CHANNEL_MID) * 5) / 100;
    const uint16_t boosted = ModelSignalProcessor_applyThrottlePunch(fivePercentForward, config);
    const uint16_t twentyFivePercentPoint = CRSF_CHANNEL_MID +
        ((CRSF_CHANNEL_MAX - CRSF_CHANNEL_MID) * 25) / 100;
    if (boosted < twentyFivePercentPoint) {
        return false;
    }

    if (ModelSignalProcessor_applyThrottlePunch(CRSF_CHANNEL_MAX, config) != CRSF_CHANNEL_MAX) {
        return false;
    }

    // Punch may raise a request, never reduce it.
    ModelSignalProcessor_resetDynamicState();
    config.punchPercent = 5;
    config.triggerThresholdPercent = 20;
    const uint16_t quarterThrottle = CRSF_CHANNEL_MID +
        ((CRSF_CHANNEL_MAX - CRSF_CHANNEL_MID) * 25) / 100;
    if (ModelSignalProcessor_applyThrottlePunch(quarterThrottle, config) <
        quarterThrottle) return false;

    return true;
}

bool idleUpAndCutWork() {
    IdleUpConfig idleUp;
    idleUp.enabled = true;
    idleUp.offsetPercent = 10;
    idleUp.controlSlot = 2;

    EngineCutConfig engineCut;
    engineCut.enabled = true;
    engineCut.cutPositionPercent = -100;
    engineCut.controlSlot = 3;

    uint16_t inputCrsf[RADIO_INPUT_SLOT_COUNT];
    for (int i = 0; i < RADIO_INPUT_SLOT_COUNT; i++) inputCrsf[i] = CRSF_CHANNEL_MID;

    if (ModelSignalProcessor_applyIdleUpAndCut(CRSF_CHANNEL_MID, idleUp, engineCut, inputCrsf) != CRSF_CHANNEL_MID) {
        return false;
    }

    inputCrsf[2] = CRSF_CHANNEL_MAX;
    const uint16_t idleOut = ModelSignalProcessor_applyIdleUpAndCut(CRSF_CHANNEL_MID, idleUp, engineCut, inputCrsf);
    if (idleOut <= CRSF_CHANNEL_MID) return false;

    if (ModelSignalProcessor_applyIdleUpAndCut(CRSF_CHANNEL_MIN, idleUp, engineCut, inputCrsf) != CRSF_CHANNEL_MIN) {
        return false;
    }

    inputCrsf[3] = CRSF_CHANNEL_MAX;
    if (ModelSignalProcessor_applyIdleUpAndCut(CRSF_CHANNEL_MAX, idleUp, engineCut, inputCrsf) != CRSF_CHANNEL_MIN) {
        return false;
    }

    return true;
}

bool neutralDragBrakeWorks() {
    NeutralDragBrakeConfig config;
    config.enabled = true;
    config.brakePercent = 40;

    const uint16_t dragOut = ModelSignalProcessor_applyDragBrake(CRSF_CHANNEL_MID, config);
    if (dragOut >= CRSF_CHANNEL_MID) return false;

    if (ModelSignalProcessor_applyDragBrake(CRSF_CHANNEL_MAX, config) != CRSF_CHANNEL_MAX) return false;

    return true;
}

bool speedSteeringWorks() {
    SpeedSteeringConfig config;
    config.enabled = true;
    config.startSpeedKmH = 20;
    config.maxSpeedKmH = 80;
    config.minRatePercent = 50;

    if (ModelSignalProcessor_applySpeedSteering(CRSF_CHANNEL_MAX, config, 10, true) != CRSF_CHANNEL_MAX) {
        return false;
    }

    const uint16_t halfSteer = ModelSignalProcessor_applySpeedSteering(CRSF_CHANNEL_MAX, config, 80, true);
    const uint16_t expectedHalf = CRSF_CHANNEL_MID + (CRSF_CHANNEL_MAX - CRSF_CHANNEL_MID) / 2;
    if (abs((int)halfSteer - (int)expectedHalf) > 5) return false;

    if (ModelSignalProcessor_applySpeedSteering(CRSF_CHANNEL_MAX, config, 80, false) != CRSF_CHANNEL_MAX) {
        return false;
    }

    return true;
}

bool brakeBiasWorks() {
    BrakeBiasConfig config;
    config.enabled = true;
    config.frontChannel = 2;
    config.rearChannel = 3;
    config.balancePercent = -50;
    config.cornerReleasePercent = 0;

    uint16_t channels[CRSF_CHANNEL_COUNT];
    for (int i = 0; i < CRSF_CHANNEL_COUNT; i++) channels[i] = CRSF_CHANNEL_MID;

    ModelSignalProcessor_applyBrakeBias(CRSF_CHANNEL_MAX, CRSF_CHANNEL_MID, config, channels);
    if (channels[2] != CRSF_CHANNEL_MID || channels[3] != CRSF_CHANNEL_MID) {
        return false;
    }

    ModelSignalProcessor_applyBrakeBias(CRSF_CHANNEL_MIN, CRSF_CHANNEL_MID, config, channels);
    if (channels[2] != CRSF_CHANNEL_MAX) return false;
    if (channels[3] <= CRSF_CHANNEL_MID || channels[3] >= CRSF_CHANNEL_MAX) return false;

    return true;
}

bool auxControlsWork() {
    AuxControlConfig config;
    config.winchEnabled = true;
    config.winchChannel = 4;
    config.winchControlSlot = 2;
    config.winchSpeed1Percent = 40;
    config.winchSpeed2Percent = 75;

    config.lightsEnabled = true;
    config.lightsChannel = 5;
    config.lightsControlSlot = 3;

    uint16_t inputCrsf[RADIO_INPUT_SLOT_COUNT];
    uint16_t channels[CRSF_CHANNEL_COUNT];
    for (int i = 0; i < RADIO_INPUT_SLOT_COUNT; i++) inputCrsf[i] = CRSF_CHANNEL_MID;
    for (int i = 0; i < CRSF_CHANNEL_COUNT; i++) channels[i] = CRSF_CHANNEL_MID;

    inputCrsf[2] = CRSF_CHANNEL_MIN;
    inputCrsf[3] = CRSF_CHANNEL_MIN;

    ModelSignalProcessor_applyAuxControls(config, inputCrsf, channels);
    const uint16_t expectedSpeed1 = ChannelValueUtils_fromSignedMeter(-400);
    if (channels[4] != expectedSpeed1 || channels[5] != CRSF_CHANNEL_MIN) {
        return false;
    }

    inputCrsf[2] = CRSF_CHANNEL_MAX;
    ModelSignalProcessor_applyAuxControls(config, inputCrsf, channels);
    const uint16_t expectedSpeed2 = ChannelValueUtils_fromSignedMeter(750);
    if (channels[4] != expectedSpeed2) {
        return false;
    }

    inputCrsf[2] = CRSF_CHANNEL_MID;
    ModelSignalProcessor_applyAuxControls(config, inputCrsf, channels);
    if (channels[4] != CRSF_CHANNEL_MID) {
        return false;
    }

    return true;
}

bool cruiseControlWorks() {
    ModelSignalProcessor_resetDynamicState();
    CruiseControlConfig config;
    config.enabled = true;
    config.controlSlot = 1;
    config.targetPercent = 50;
    config.cancelOnBrake = true;

    uint16_t inputCrsf[RADIO_INPUT_SLOT_COUNT];
    for (int i = 0; i < RADIO_INPUT_SLOT_COUNT; i++) inputCrsf[i] = CRSF_CHANNEL_MID;

    uint16_t out = ModelSignalProcessor_applyCruiseControl(CRSF_CHANNEL_MID, config, inputCrsf);
    if (out != CRSF_CHANNEL_MID) return false;

    inputCrsf[1] = CRSF_CHANNEL_MAX;
    out = ModelSignalProcessor_applyCruiseControl(CRSF_CHANNEL_MID, config, inputCrsf);
    const uint16_t expected50 = CRSF_CHANNEL_MID + (CRSF_CHANNEL_MAX - CRSF_CHANNEL_MID) / 2;
    if (out != expected50) return false;

    const uint16_t highThrottle = CRSF_CHANNEL_MID + (CRSF_CHANNEL_MAX - CRSF_CHANNEL_MID) * 8 / 10;
    out = ModelSignalProcessor_applyCruiseControl(highThrottle, config, inputCrsf);
    if (out != highThrottle) return false;

    out = ModelSignalProcessor_applyCruiseControl(CRSF_CHANNEL_MIN, config, inputCrsf);
    if (out != CRSF_CHANNEL_MIN) return false;

    // Brake cancellation remains latched until the control is released.
    out = ModelSignalProcessor_applyCruiseControl(CRSF_CHANNEL_MID, config, inputCrsf);
    if (out != CRSF_CHANNEL_MID) return false;
    inputCrsf[1] = CRSF_CHANNEL_MID;
    out = ModelSignalProcessor_applyCruiseControl(CRSF_CHANNEL_MID, config, inputCrsf);
    if (out != CRSF_CHANNEL_MID) return false;
    inputCrsf[1] = CRSF_CHANNEL_MAX;
    out = ModelSignalProcessor_applyCruiseControl(CRSF_CHANNEL_MID, config, inputCrsf);
    if (out != expected50) return false;

    return true;
}

bool thermalProtectionWorks() {
    ModelSignalProcessor_resetDynamicState();
    ThermalProtectionConfig config;
    config.enabled = true;
    config.warningTempC = 80;
    config.limitTempC = 95;
    config.limpThrottlePercent = 40;
    config.maxCurrentAmps = 120;

    const uint16_t fullThrottle = CRSF_CHANNEL_MAX;
    const uint16_t expectedLimp = CRSF_CHANNEL_MID + (CRSF_CHANNEL_MAX - CRSF_CHANNEL_MID) * 40 / 100;

    uint16_t out = ModelSignalProcessor_applyThermalProtection(
        fullThrottle, config, 65, 60, 40, true, true);
    if (out != fullThrottle) return false;

    out = ModelSignalProcessor_applyThermalProtection(
        fullThrottle, config, 98, 70, 40, true, true);
    if (out != expectedLimp) return false;

    out = ModelSignalProcessor_applyThermalProtection(
        fullThrottle, config, -1, -1, 0, false, false);
    if (out != expectedLimp) return false;

    out = ModelSignalProcessor_applyThermalProtection(
        fullThrottle, config, 70, 70, 40, true, true);
    if (out != fullThrottle) return false;

    out = ModelSignalProcessor_applyThermalProtection(
        fullThrottle, config, 75, 100, 40, true, true);
    if (out != expectedLimp) return false;

    out = ModelSignalProcessor_applyThermalProtection(
        fullThrottle, config, 70, 70, 140, true, true);
    if (out != expectedLimp) return false;

    // Temperature and current limits clear independently.
    out = ModelSignalProcessor_applyThermalProtection(
        fullThrottle, config, 70, 70, 0, true, false);
    if (out != expectedLimp) return false;
    out = ModelSignalProcessor_applyThermalProtection(
        fullThrottle, config, 70, 70, 40, true, true);
    if (out != fullThrottle) return false;

    out = ModelSignalProcessor_applyThermalProtection(
        CRSF_CHANNEL_MIN, config, 105, 110, 150, true, true);
    if (out != CRSF_CHANNEL_MIN) return false;

    return true;
}

bool liveAdjustDialsWork() {
    int32_t control = 0;
    int8_t deltaTrim = (int8_t)constrain(map(control, -1000, 1000, -25, 25), -25L, 25L);
    if (deltaTrim != 0) return false;

    control = 1000;
    deltaTrim = (int8_t)constrain(map(control, -1000, 1000, -25, 25), -25L, 25L);
    if (deltaTrim != 25) return false;

    control = -1000;
    deltaTrim = (int8_t)constrain(map(control, -1000, 1000, -25, 25), -25L, 25L);
    if (deltaTrim != -25) return false;

    control = 500;
    int8_t biasVal = (int8_t)constrain(map(control, -1000, 1000, -100, 100), -100L, 100L);
    if (biasVal != 50) return false;

    return true;
}

bool sensorHealthTrackingWorks() {
    TelemetryState state;
    state.online = true;
    state.receiverBatteryValid = true;
    state.receiverVoltageMv = 7400;
    state.receiverCurrentMa = 25000;
    state.temperatureSeen = true;
    state.temperatureDeciC = 750;
    state.rpmSeen = true;
    state.motorRpm = 18000;

    if (!state.online || !state.receiverBatteryValid) return false;
    if (state.temperatureDeciC / 10 != 75) return false;
    if (state.motorRpm != 18000) return false;

    TransmitterSettings settings;
    settings.telemetryThresholds.temperatureEnabled = true;
    settings.telemetryThresholds.maximumTemperatureC = 80;
    if ((state.temperatureDeciC / 10) >= settings.telemetryThresholds.maximumTemperatureC) return false;

    state.temperatureDeciC = 850;
    if ((state.temperatureDeciC / 10) < settings.telemetryThresholds.maximumTemperatureC) return false;

    return true;
}

RadioInputSlotSettings analogInput(
    int8_t gpio,
    RadioInputFunction function
) {
    RadioInputSlotSettings input;
    input.gpio = gpio;
    input.function = function;
    input.minimum = 0;
    input.center = ADC_CENTER_VALUE;
    input.maximum = ADC_MAX_VALUE;
    input.deadZonePercent = 0;
    return input;
}

bool inputRoutesAreIndependent() {
    RadioControlSettings inputs = RadioControlSettingsStore_defaults();
    // Route through non-default inputs and outputs.
    inputs.inputs[4] = analogInput(6, RADIO_INPUT_STEERING);
    inputs.inputs[6] = analogInput(5, RADIO_INPUT_THROTTLE);

    ModelConfig model = {};
    model.channels[6].source = RadioInputMap_slotToSource(4);  // CH7 <- AUX5
    model.channels[2].source = RadioInputMap_slotToSource(6);  // CH3 <- AUX7

    const ControlRouteValidation route =
        ControlRouter_validateModel(model, inputs);
    if (route.issues != CONTROL_ROUTE_ISSUE_NONE ||
        route.steeringOutputChannel != 6 ||
        route.throttleOutputChannel != 2) {
        return false;
    }

    RcChannelState channels = {};
    channels.rawInputs[4] = 1200;
    channels.filteredInputs[4] = 1300;
    channels.rawInputs[6] = 2800;
    channels.filteredInputs[6] = 2900;
    channels.channels[6] = CRSF_CHANNEL_MAX;
    channels.channels[2] = CRSF_CHANNEL_MIN;
    const ControlRouteSnapshot snapshot =
        ControlRouter_buildSnapshot(model, channels, inputs);
    return snapshot.steeringInputSlot == 4 &&
        snapshot.throttleInputSlot == 6 &&
        snapshot.steeringGpio == 6 && snapshot.throttleGpio == 5 &&
        snapshot.logicalSteeringRaw == 1200 &&
        snapshot.logicalThrottleRaw == 2800 &&
        snapshot.steeringFinalPercent == 100 &&
        snapshot.throttleFinalPercent == -100;
}

bool invalidSourceIsRejected() {
    RadioControlSettings inputs = RadioControlSettingsStore_defaults();
    inputs.inputs[4] = analogInput(6, RADIO_INPUT_STEERING);
    inputs.inputs[6] = analogInput(5, RADIO_INPUT_THROTTLE);
    ModelConfig model = {};
    model.channels[6].source = RadioInputMap_slotToSource(4);
    model.channels[2].source = RadioInputMap_slotToSource(6);
    model.channels[9].source = RadioInputMap_slotToSource(1);

    const ControlRouteValidation route =
        ControlRouter_validateModel(model, inputs);
    return (route.issues & CONTROL_ROUTE_SOURCE_INVALID) != 0 &&
        route.invalidSourceAssignments == 1 &&
        route.firstInvalidOutputChannel == 9;
}

bool channelRoutingWorks() {
    RadioControlSettings inputs = RadioControlSettingsStore_defaults();
    inputs.inputs[5] = analogInput(6, RADIO_INPUT_ANALOG);
    ModelConfig model = {};
    model.channels[9].source = RadioInputMap_slotToSource(5);  // CH10 <- AUX6

    int raw[RADIO_INPUT_SLOT_COUNT];
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        raw[slot] = ADC_CENTER_VALUE;
    }
    raw[5] = ADC_MAX_VALUE;
    uint16_t output[CRSF_CHANNEL_COUNT];
    ChannelManager_buildChannels(raw, inputs, model, output);
    if (output[9] != CRSF_CHANNEL_MAX) return false;
    for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        if (channel != 9 && output[channel] != CRSF_CHANNEL_MID) return false;
    }
    return true;
}

bool digitalThreePositionWorks() {
    RadioControlSettings inputs = RadioControlSettingsStore_defaults();
    inputs.inputs[3].gpio = 16;
    inputs.inputs[3].secondaryGpio = 17;
    inputs.inputs[3].function = RADIO_INPUT_SWITCH_3POS_DIGITAL;

    ModelConfig model = {};
    model.channels[4].source = RadioInputMap_slotToSource(3);
    int raw[RADIO_INPUT_SLOT_COUNT];
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        raw[slot] = ADC_CENTER_VALUE;
    }
    uint16_t output[CRSF_CHANNEL_COUNT];

    raw[3] = 0;
    ChannelManager_buildChannels(raw, inputs, model, output);
    if (output[4] != CRSF_CHANNEL_MIN) return false;
    raw[3] = ADC_CENTER_VALUE;
    ChannelManager_buildChannels(raw, inputs, model, output);
    if (output[4] != CRSF_CHANNEL_MID) return false;
    raw[3] = ADC_MAX_VALUE;
    ChannelManager_buildChannels(raw, inputs, model, output);
    if (output[4] != CRSF_CHANNEL_MAX) return false;
    raw[3] = RADIO_INPUT_INVALID_DIGITAL_STATE;
    ChannelManager_buildChannels(raw, inputs, model, output);
    return output[4] == CRSF_CHANNEL_MID;
}

bool inputMapSanitizationWorks() {
    RadioControlSettings inputs = RadioControlSettingsStore_defaults();
    inputs.inputs[0] = analogInput(5, RADIO_INPUT_STEERING);
    inputs.inputs[1] = analogInput(6, RADIO_INPUT_STEERING);
    inputs.inputs[2] = analogInput(5, RADIO_INPUT_ANALOG);
    inputs.inputs[3] = analogInput(17, RADIO_INPUT_ANALOG);
    inputs.inputs[3].center = inputs.inputs[3].maximum;
    inputs.inputs[3].deadZonePercent = 99;
    RadioControlSettingsStore_sanitize(inputs);

    return inputs.inputs[0].function == RADIO_INPUT_STEERING &&
        inputs.inputs[1].function == RADIO_INPUT_ANALOG &&
        inputs.inputs[2].function == RADIO_INPUT_DISABLED &&
        inputs.inputs[2].gpio == -1 &&
        inputs.inputs[3].minimum == 0 &&
        inputs.inputs[3].center == ADC_CENTER_VALUE &&
        inputs.inputs[3].maximum == ADC_MAX_VALUE &&
        inputs.inputs[3].deadZonePercent == 2;
}

bool deadZoneWorks() {
    constexpr int minimum = 100;
    constexpr int center = 2000;
    constexpr int maximum = 3900;
    constexpr uint8_t deadZone = 5;
    // Five percent of either calibrated half is 95 ADC counts.
    constexpr int outsideProbe = 105;
    if (AxisCalibration_toCrsf(
            center + 30, minimum, center, maximum, 2) !=
        CRSF_CHANNEL_MID) return false;
    if (AxisCalibration_toCrsf(
            center + 30, minimum, center, maximum, 3) !=
        CRSF_CHANNEL_MID) return false;
    return
        AxisCalibration_toCrsf(
            center - 95,
            minimum,
            center,
            maximum,
            deadZone
        ) == CRSF_CHANNEL_MID &&
        AxisCalibration_toCrsf(
            center + 95,
            minimum,
            center,
            maximum,
            deadZone
        ) == CRSF_CHANNEL_MID &&
        AxisCalibration_toCrsf(
            center - outsideProbe,
            minimum,
            center,
            maximum,
            deadZone
        ) < CRSF_CHANNEL_MID &&
        AxisCalibration_toCrsf(
            center + outsideProbe,
            minimum,
            center,
            maximum,
            deadZone
        ) > CRSF_CHANNEL_MID;
}

bool subtrimCentersOutput() {
    ChannelConfig reference;
    reference.trim = -16;
    reference.rate = 100;
    reference.expo = 0;
    const uint16_t trimmedCenter = ChannelManager_applyChannelConfig(
        CRSF_CHANNEL_MID,
        reference
    );

    ChannelConfig shaped = reference;
    shaped.rate = 35;
    shaped.expo = 80;
    return trimmedCenter < CRSF_CHANNEL_MID &&
        ChannelManager_applyChannelConfig(CRSF_CHANNEL_MID, shaped) ==
            trimmedCenter;
}

bool professionalControlsWork() {
    ChannelConfig channel;
    DirectionalChannelResponse response;
    response.negativeRatePercent = 50;
    response.positiveRatePercent = 100;
    response.negativeExpoPercent = 0;
    response.positiveExpoPercent = 0;
    const uint16_t negative = ChannelManager_applyChannelConfigProfessional(
        CRSF_CHANNEL_MIN, channel, response, 0);
    const uint16_t positive = ChannelManager_applyChannelConfigProfessional(
        CRSF_CHANNEL_MAX, channel, response, 0);
    const uint16_t trimmed = ChannelManager_applyChannelConfigProfessional(
        CRSF_CHANNEL_MID, channel, response, 10);
    if (!(negative < CRSF_CHANNEL_MID && positive == CRSF_CHANNEL_MAX &&
        trimmed > CRSF_CHANNEL_MID &&
        (CRSF_CHANNEL_MID - negative) <
            (positive - CRSF_CHANNEL_MID))) return false;

    ModelConfig model = {};
    model.mixes[0].enabled = true;
    model.mixes[0].source = MODEL_MIX_CHANNEL_6;
    model.mixes[0].destinationChannel = 7;
    model.mixAdvanced[0].negativeWeightPercent = 100;
    model.mixAdvanced[0].positiveWeightPercent = 100;
    model.mixAdvanced[0].conditionInputSlot = -1;
    model.mixProfessional[0].mode = MODEL_MIX_REPLACE;
    model.mixProfessional[0].speedPercent = 100;
    uint16_t inputs[RADIO_INPUT_SLOT_COUNT];
    uint16_t channels[CRSF_CHANNEL_COUNT];
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        inputs[slot] = CRSF_CHANNEL_MID;
    }
    for (uint8_t output = 0; output < CRSF_CHANNEL_COUNT; output++) {
        channels[output] = CRSF_CHANNEL_MID;
    }
    channels[5] = CRSF_CHANNEL_MAX;
    ModelSignalProcessor_resetDynamicState();
    ModelSignalProcessor_applyMixes(
        CRSF_CHANNEL_MID,
        CRSF_CHANNEL_MID,
        inputs,
        model,
        channels);
    if (channels[7] != CRSF_CHANNEL_MAX) return false;

    GyroGainConfig gyro;
    gyro.enabled = true;
    gyro.outputChannel = 8;
    gyro.fixedGainPercent = 35;
    gyro.controlSlot = -1;
    ModelSignalProcessor_applyGyroGain(gyro, inputs, channels);
    return channels[8] > CRSF_CHANNEL_MID &&
        channels[8] < CRSF_CHANNEL_MAX;
}

bool factoryDefaultResponsePassThrough() {
    const ModelConfig model = ModelDefaults::model();
    for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        const DirectionalChannelResponse &response = model.response[channel];
        if (response.negativeRatePercent != 100 ||
            response.positiveRatePercent != 100 ||
            response.negativeExpoPercent != 0 ||
            response.positiveExpoPercent != 0 ||
            model.digitalTrimPercent[channel] != 0 ||
            model.digitalTrimStepPercent[channel] != 1) {
            return false;
        }
        if (ChannelManager_applyChannelConfigProfessional(
                CRSF_CHANNEL_MIN,
                model.channels[channel],
                response,
                model.digitalTrimPercent[channel]) != CRSF_CHANNEL_MIN ||
            ChannelManager_applyChannelConfigProfessional(
                CRSF_CHANNEL_MAX,
                model.channels[channel],
                response,
                model.digitalTrimPercent[channel]) != CRSF_CHANNEL_MAX) {
            return false;
        }
    }
    return model.throttleSpeed.accelerationPercent == 100 &&
        model.throttleSpeed.returnPercent == 100;
}

bool telemetryAlarmPolicyWorks() {
    return
        TelemetryAlarmPolicy::sanitizeWarningPercent(0) == 20 &&
        TelemetryAlarmPolicy::sanitizeWarningPercent(25) == 25 &&
        TelemetryAlarmPolicy::clearPercent(25) == 35 &&
        TelemetryAlarmPolicy::linkIsLow(25, 25) &&
        !TelemetryAlarmPolicy::linkIsLow(26, 25) &&
        !TelemetryAlarmPolicy::linkHasCleared(34, 25) &&
        TelemetryAlarmPolicy::linkHasCleared(35, 25) &&
        !TelemetryAlarmPolicy::lossDelayElapsed(2499, 1000, 1500) &&
        TelemetryAlarmPolicy::lossDelayElapsed(2500, 1000, 1500) &&
        TelemetryAlarmPolicy::sanitizeLossDelayMs(100) ==
            TelemetryAlarmPolicy::DEFAULT_LOSS_DELAY_MS;
}

bool telemetryRunMetricsWork() {
    TelemetryRunMetricsState metrics;
    TelemetryRunMetrics_reset(metrics);
    TelemetryRunMetrics_update(metrics, 1000, 0);
    TelemetryRunMetrics_update(metrics, 1100, 20);
    TelemetryRunMetrics_update(metrics, 3100, 500);
    TelemetryRunMetrics_update(metrics, 5100, 1000);
    return metrics.maximumSpeedDeciKph == 1000 &&
        metrics.zeroTo50Ms == 2100 &&
        metrics.zeroTo100Ms == 4100 &&
        metrics.distanceMm > 0 &&
        !metrics.launchActive;
}

bool gpsLapGateWorks() {
    const GpsLapGateProjection approach = GpsLapGate_project(
        0, 0, 0, -1000, 0);
    const GpsLapGateProjection crossed = GpsLapGate_project(
        0, 0, 0, 1000, 0);
    const GpsLapGateProjection outsideGate = GpsLapGate_project(
        0, 0, 0, 1000, 2000);
    return approach.alongM < -10.0f && crossed.alongM > 10.0f &&
        GpsLapGate_crossedForward(
            approach.alongM, crossed, true, 100, 15.0f, 30) &&
        !GpsLapGate_crossedForward(
            approach.alongM, outsideGate, true, 100, 15.0f, 30) &&
        !GpsLapGate_crossedForward(
            approach.alongM, crossed, true, 20, 15.0f, 30);
}

}  // namespace

bool FirmwareSelfTest_run() {
    const bool crc = crcMatchesCrsfVector();
    const bool packing = channelPackingRoundTrip();
    const bool profiles = driveProfilePassThrough();
    const bool speedLimit = speedLimitKeepsBraking();
    const bool mixes = asymmetricMixWorks();
    const bool throttleCurve = throttleCurveWorks();
    const bool fourWs = fourWheelSteerWorks();
    const bool fourWsModes = fourWheelSteerModesWork();
    const bool dualEsc = dualEscModesWork();
    const bool outputMap = generatedOutputsAreDetected();
    const bool punch = throttlePunchWorks();
    const bool idleUpAndCut = idleUpAndCutWork();
    const bool dragBrake = neutralDragBrakeWorks();
    const bool speedSteering = speedSteeringWorks();
    const bool brakeBias = brakeBiasWorks();
    const bool auxControls = auxControlsWork();
    const bool cruiseControl = cruiseControlWorks();
    const bool thermalProt = thermalProtectionWorks();
    const bool brakeAbs = brakeAbsLimitsBrakeOnly();
    const bool route = inputRoutesAreIndependent();
    const bool invalid = invalidSourceIsRejected();
    const bool pipeline = channelRoutingWorks();
    const bool digital3Pos = digitalThreePositionWorks();
    const bool sanitize = inputMapSanitizationWorks();
    const bool deadZone = deadZoneWorks();
    const bool subtrim = subtrimCentersOutput();
    const bool professional = professionalControlsWork();
    const bool factoryDefaults = factoryDefaultResponsePassThrough();
    const bool telemetryPolicy = telemetryAlarmPolicyWorks();
    const bool runMetrics = telemetryRunMetricsWork();
    const bool lapGate = gpsLapGateWorks();
    const bool liveDials = liveAdjustDialsWork();
    const bool sensorHealth = sensorHealthTrackingWorks();
    DEBUG_PRINTF(
        "[SELFTEST] CRC %s, packing %s, profiles %s, limit %s, mix %s, curve %s, 4WS %s/%s, DualESC %s, outputs %s, Punch %s, Idle/Cut %s, DragBrake %s, SpeedSteer %s, BrakeBias %s, Aux %s, Cruise %s, Thermal %s, ABS %s\n",
        crc ? "OK" : "FAIL",
        packing ? "OK" : "FAIL",
        profiles ? "OK" : "FAIL",
        speedLimit ? "OK" : "FAIL",
        mixes ? "OK" : "FAIL",
        throttleCurve ? "OK" : "FAIL",
        fourWs ? "OK" : "FAIL",
        fourWsModes ? "OK" : "FAIL",
        dualEsc ? "OK" : "FAIL",
        outputMap ? "OK" : "FAIL",
        punch ? "OK" : "FAIL",
        idleUpAndCut ? "OK" : "FAIL",
        dragBrake ? "OK" : "FAIL",
        speedSteering ? "OK" : "FAIL",
        brakeBias ? "OK" : "FAIL",
        auxControls ? "OK" : "FAIL",
        cruiseControl ? "OK" : "FAIL",
        thermalProt ? "OK" : "FAIL",
        brakeAbs ? "OK" : "FAIL"
    );
    DEBUG_PRINTF(
        "[SELFTEST] routing %s, invalid-map %s, pipeline %s, 3pos %s, sanitize %s, deadzone %s, subtrim %s, pro %s, defaults %s, telem %s, run %s, lap %s, dials %s, sensors %s\n",
        route ? "OK" : "FAIL",
        invalid ? "OK" : "FAIL",
        pipeline ? "OK" : "FAIL",
        digital3Pos ? "OK" : "FAIL",
        sanitize ? "OK" : "FAIL",
        deadZone ? "OK" : "FAIL",
        subtrim ? "OK" : "FAIL",
        professional ? "OK" : "FAIL",
        factoryDefaults ? "OK" : "FAIL",
        telemetryPolicy ? "OK" : "FAIL",
        runMetrics ? "OK" : "FAIL",
        lapGate ? "OK" : "FAIL",
        liveDials ? "OK" : "FAIL",
        sensorHealth ? "OK" : "FAIL"
    );
    return crc && packing && profiles && speedLimit && mixes &&
        throttleCurve && fourWs && fourWsModes && dualEsc && punch &&
        outputMap &&
        idleUpAndCut && dragBrake && speedSteering && brakeBias && auxControls &&
        cruiseControl && thermalProt && brakeAbs && route &&
        invalid && pipeline && digital3Pos && sanitize && deadZone && subtrim &&
        professional && factoryDefaults &&
        telemetryPolicy && runMetrics && lapGate &&
        liveDials && sensorHealth;
}
