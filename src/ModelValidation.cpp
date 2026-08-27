#include "ModelValidation.h"

#include <cstdio>

#include <Arduino.h>
#include <string.h>

#include "ModelInputReferences.h"
#include "RadioInputMap.h"
#include "RxBatteryCalibration.h"
#include "ThrottleCurveUtils.h"

namespace {

ModelConfig sanitizeBefore;

static bool sanitizeModelExtensions(ModelConfig &model) {
    sanitizeBefore = model;
    model.vehicleDescription[sizeof(model.vehicleDescription) - 1] = '\0';
    if (model.vehicleDescription[0] == '\0' ||
        strcmp(model.vehicleDescription, "ACTIVE PROFILE") == 0) {
        snprintf(
            model.vehicleDescription,
            sizeof(model.vehicleDescription),
            "NO DESCRIPTION"
        );
    }
    static const char *const DEFAULT_NAMES[DRIVE_PROFILE_COUNT] = {
        "TRACK", "RAIN", "SPEED LIMIT"
    };
    model.driveProfiles.activeProfile = constrain(
        (int)model.driveProfiles.activeProfile,
        0,
        DRIVE_PROFILE_COUNT - 1
    );
    for (uint8_t profile = 0; profile < DRIVE_PROFILE_COUNT; profile++) {
        DriveProfileConfig &config = model.driveProfiles.profiles[profile];
        config.steeringRatePercent = constrain(
            (int)config.steeringRatePercent, 0, 100);
        config.steeringExpoPercent = constrain(
            (int)config.steeringExpoPercent, -100, 100);
        config.throttleRatePercent = constrain(
            (int)config.throttleRatePercent, 0, 100);
        config.throttleExpoPercent = constrain(
            (int)config.throttleExpoPercent, -100, 100);
        model.driveProfileBrakeRatePercent[profile] = constrain(
            (int)model.driveProfileBrakeRatePercent[profile], 0, 100);
        model.driveProfileNames[profile][DRIVE_PROFILE_NAME_LENGTH - 1] = '\0';
        if (model.driveProfileNames[profile][0] == '\0') {
            snprintf(
                model.driveProfileNames[profile],
                DRIVE_PROFILE_NAME_LENGTH,
                "%s",
                DEFAULT_NAMES[profile]
            );
        }
    }
    for (uint8_t index = 0; index < MODEL_MIX_COUNT; index++) {
        if (model.mixes[index].source >= MODEL_MIX_SOURCE_COUNT) {
            model.mixes[index].source = MODEL_MIX_STEERING;
        }
        ModelMixAdvancedConfig &advanced = model.mixAdvanced[index];
        advanced.negativeWeightPercent = constrain(
            (int)advanced.negativeWeightPercent, -100, 100);
        advanced.positiveWeightPercent = constrain(
            (int)advanced.positiveWeightPercent, -100, 100);
        if (advanced.conditionInputSlot < -1 ||
            advanced.conditionInputSlot >= RADIO_INPUT_SLOT_COUNT) {
            advanced.conditionInputSlot = -1;
        }
        ModelMixProfessionalConfig &professional =
            model.mixProfessional[index];
        if (professional.mode > MODEL_MIX_REPLACE) {
            professional.mode = MODEL_MIX_ADD;
        }
        professional.offsetPercent = (int8_t)constrain(
            (int)professional.offsetPercent, -100, 100);
        professional.speedPercent = (uint8_t)constrain(
            (int)professional.speedPercent, 1, 100);
    }
    if (model.throttleHoldControlSlot < -1 ||
        model.throttleHoldControlSlot >= RADIO_INPUT_SLOT_COUNT) {
        model.throttleHoldControlSlot = -1;
    }
    if (model.driveModeControlSlot < -1 ||
        model.driveModeControlSlot >= RADIO_INPUT_SLOT_COUNT) {
        model.driveModeControlSlot = -1;
    }
    if (model.brakeAbsControlSlot < -1 ||
        model.brakeAbsControlSlot >= RADIO_INPUT_SLOT_COUNT) {
        model.brakeAbsControlSlot = -1;
    }
    for (uint8_t timer = 0; timer < 2; timer++) {
        if (model.timerButtonStartChannel[timer] < -1 ||
            model.timerButtonStartChannel[timer] >= CRSF_CHANNEL_COUNT) {
            model.timerButtonStartChannel[timer] = -1;
        }
    }
    for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        DirectionalChannelResponse &response = model.response[channel];
        response.negativeRatePercent = (uint8_t)constrain(
            (int)response.negativeRatePercent, 0, 100);
        response.positiveRatePercent = (uint8_t)constrain(
            (int)response.positiveRatePercent, 0, 100);
        response.negativeExpoPercent = (int8_t)constrain(
            (int)response.negativeExpoPercent, -100, 100);
        response.positiveExpoPercent = (int8_t)constrain(
            (int)response.positiveExpoPercent, -100, 100);
        model.digitalTrimPercent[channel] = (int8_t)constrain(
            (int)model.digitalTrimPercent[channel], -100, 100);
        model.digitalTrimStepPercent[channel] = (uint8_t)constrain(
            (int)model.digitalTrimStepPercent[channel], 1, 20);
    }
    if (model.failsafe.mode < FAILSAFE_HOLD ||
        model.failsafe.mode > FAILSAFE_CUSTOM) {
        model.failsafe.mode = FAILSAFE_HOLD;
    }
    for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        model.failsafe.channelPercent[channel] = (int8_t)constrain(
            (int)model.failsafe.channelPercent[channel], -100, 100);
    }
    model.throttleSpeed.accelerationPercent = (uint8_t)constrain(
        (int)model.throttleSpeed.accelerationPercent, 1, 100);
    model.throttleSpeed.returnPercent = (uint8_t)constrain(
        (int)model.throttleSpeed.returnPercent, 1, 100);
    model.brakeAbsProfessional.delayMs = (uint16_t)constrain(
        (int)model.brakeAbsProfessional.delayMs, 0, 2000);
    model.brakeAbsProfessional.dutyPercent = (uint8_t)constrain(
        (int)model.brakeAbsProfessional.dutyPercent, 5, 95);
    model.brakeAbsProfessional.steeringMixPercent = (uint8_t)constrain(
        (int)model.brakeAbsProfessional.steeringMixPercent, 0, 100);
    if (model.fourWsModeControlSlot < -1 ||
        model.fourWsModeControlSlot >= RADIO_INPUT_SLOT_COUNT) {
        model.fourWsModeControlSlot = -1;
    }
    GyroGainConfig &gyro = model.gyroGain;
    gyro.outputChannel = (uint8_t)constrain(
        (int)gyro.outputChannel, 0, CRSF_CHANNEL_COUNT - 1);
    if (gyro.controlSlot < -1 ||
        gyro.controlSlot >= RADIO_INPUT_SLOT_COUNT) gyro.controlSlot = -1;
    gyro.fixedGainPercent = (int8_t)constrain(
        (int)gyro.fixedGainPercent, -100, 100);
    gyro.minimumGainPercent = (int8_t)constrain(
        (int)gyro.minimumGainPercent, -100, 100);
    gyro.maximumGainPercent = (int8_t)constrain(
        (int)gyro.maximumGainPercent, -100, 100);
    if (gyro.minimumGainPercent > gyro.maximumGainPercent) {
        const int8_t swap = gyro.minimumGainPercent;
        gyro.minimumGainPercent = gyro.maximumGainPercent;
        gyro.maximumGainPercent = swap;
    }
    for (uint8_t index = 0;
         index < MODEL_CONTROL_ASSIGNMENT_COUNT;
         index++) {
        ModelControlAssignment &assignment = model.controlAssignments[index];
        if (assignment.inputSlot < -1 ||
            assignment.inputSlot >= RADIO_INPUT_SLOT_COUNT) {
            assignment.inputSlot = -1;
        }
        if (assignment.action >= MODEL_CONTROL_ACTION_COUNT) {
            assignment.action = MODEL_CONTROL_NONE;
        }
        assignment.targetChannel = (uint8_t)constrain(
            (int)assignment.targetChannel, 0, CRSF_CHANNEL_COUNT - 1);
        assignment.stepPercent = (uint8_t)constrain(
            (int)assignment.stepPercent, 1, 20);
    }

    DualEscConfig &dualEsc = model.dualEsc;
    if (dualEsc.mode > DUAL_ESC_SYNC_TWIN) dualEsc.mode = DUAL_ESC_MOA_CRAWLER;
    dualEsc.primaryChannel = (uint8_t)constrain(
        (int)dualEsc.primaryChannel, 0, CRSF_CHANNEL_COUNT - 1);
    dualEsc.secondaryChannel = (uint8_t)constrain(
        (int)dualEsc.secondaryChannel, 0, CRSF_CHANNEL_COUNT - 1);
    if (dualEsc.primaryChannel == dualEsc.secondaryChannel) dualEsc.enabled = false;
    dualEsc.biasPercent = (int8_t)constrain((int)dualEsc.biasPercent, -100, 100);
    if (dualEsc.biasControlSlot < -1 ||
        dualEsc.biasControlSlot >= RADIO_INPUT_SLOT_COUNT) {
        dualEsc.biasControlSlot = -1;
    }
    if (dualEsc.digControlSlot < -1 ||
        dualEsc.digControlSlot >= RADIO_INPUT_SLOT_COUNT) {
        dualEsc.digControlSlot = -1;
    }
    dualEsc.diffThrustGainPercent = (uint8_t)constrain(
        (int)dualEsc.diffThrustGainPercent, 0, 100);

    ThrottlePunchConfig &punch = model.throttlePunch;
    punch.punchPercent = (uint8_t)constrain((int)punch.punchPercent, 0, 100);
    punch.durationMs = (uint16_t)constrain((int)punch.durationMs, 0, 2000);
    punch.triggerThresholdPercent = (uint8_t)constrain(
        (int)punch.triggerThresholdPercent, 1, 20);

    IdleUpConfig &idleUp = model.idleUp;
    idleUp.offsetPercent = (int8_t)constrain((int)idleUp.offsetPercent, 0, 50);
    if (idleUp.controlSlot < -1 || idleUp.controlSlot >= RADIO_INPUT_SLOT_COUNT) {
        idleUp.controlSlot = -1;
    }
    EngineCutConfig &engineCut = model.engineCut;
    engineCut.cutPositionPercent = (int8_t)constrain(
        (int)engineCut.cutPositionPercent, -100, 0);
    if (engineCut.controlSlot < -1 ||
        engineCut.controlSlot >= RADIO_INPUT_SLOT_COUNT) {
        engineCut.controlSlot = -1;
    }
    model.dragBrake.brakePercent = (uint8_t)constrain(
        (int)model.dragBrake.brakePercent, 0, 100);

    SpeedSteeringConfig &speedSteering = model.speedSteering;
    speedSteering.startSpeedKmH = (uint8_t)constrain(
        (int)speedSteering.startSpeedKmH, 0, 200);
    speedSteering.maxSpeedKmH = (uint8_t)constrain(
        (int)speedSteering.maxSpeedKmH, 1, 250);
    if (speedSteering.maxSpeedKmH <= speedSteering.startSpeedKmH) {
        speedSteering.maxSpeedKmH = (uint8_t)constrain(
            (int)speedSteering.startSpeedKmH + 1, 1, 250);
    }
    speedSteering.minRatePercent = (uint8_t)constrain(
        (int)speedSteering.minRatePercent, 10, 100);

    BrakeBiasConfig &brakeBias = model.brakeBias;
    brakeBias.frontChannel = (uint8_t)constrain(
        (int)brakeBias.frontChannel, 0, CRSF_CHANNEL_COUNT - 1);
    brakeBias.rearChannel = (uint8_t)constrain(
        (int)brakeBias.rearChannel, 0, CRSF_CHANNEL_COUNT - 1);
    if (brakeBias.frontChannel == brakeBias.rearChannel) brakeBias.enabled = false;
    brakeBias.balancePercent = (int8_t)constrain(
        (int)brakeBias.balancePercent, -100, 100);
    brakeBias.cornerReleasePercent = (uint8_t)constrain(
        (int)brakeBias.cornerReleasePercent, 0, 100);

    AuxControlConfig &aux = model.auxControl;
    aux.winchChannel = (uint8_t)constrain(
        (int)aux.winchChannel, 0, CRSF_CHANNEL_COUNT - 1);
    aux.winchSpeed1Percent = (uint8_t)constrain(
        (int)aux.winchSpeed1Percent, 0, 100);
    aux.winchSpeed2Percent = (uint8_t)constrain(
        (int)aux.winchSpeed2Percent, 0, 100);
    aux.lightsChannel = (uint8_t)constrain(
        (int)aux.lightsChannel, 0, CRSF_CHANNEL_COUNT - 1);
    if (aux.winchEnabled && aux.lightsEnabled &&
        aux.winchChannel == aux.lightsChannel) {
        aux.lightsEnabled = false;
    }
    if (aux.winchControlSlot < -1 ||
        aux.winchControlSlot >= RADIO_INPUT_SLOT_COUNT) {
        aux.winchControlSlot = -1;
    }
    if (aux.lightsControlSlot < -1 ||
        aux.lightsControlSlot >= RADIO_INPUT_SLOT_COUNT) {
        aux.lightsControlSlot = -1;
    }

    CruiseControlConfig &cruise = model.cruiseControl;
    cruise.targetPercent = (uint8_t)constrain(
        (int)cruise.targetPercent, 1, 100);
    if (cruise.controlSlot < -1 ||
        cruise.controlSlot >= RADIO_INPUT_SLOT_COUNT) {
        cruise.controlSlot = -1;
    }

    ThermalProtectionConfig &thermal = model.thermalProtection;
    thermal.warningTempC = (uint8_t)constrain(
        (int)thermal.warningTempC, 0, 120);
    thermal.limitTempC = (uint8_t)constrain(
        (int)thermal.limitTempC, 1, 130);
    if (thermal.warningTempC > thermal.limitTempC) {
        thermal.warningTempC = thermal.limitTempC;
    }
    thermal.limpThrottlePercent = (uint8_t)constrain(
        (int)thermal.limpThrottlePercent, 10, 60);
    thermal.maxCurrentAmps = (uint16_t)constrain(
        (int)thermal.maxCurrentAmps, 0, 300);

    for (uint8_t index = 0; index < 2; index++) {
        if (model.dashboard.cards[index] >= DASHBOARD_CARD_COUNT) {
            model.dashboard.cards[index] = index == 0
                ? DASHBOARD_CARD_TIMER_1
                : DASHBOARD_CARD_TIMER_2;
        }
    }
    for (uint8_t index = 0; index < 4; index++) {
        if (model.dashboard.shortcuts[index] >= DASHBOARD_SHORTCUT_COUNT) {
            static const DashboardShortcutType DEFAULTS[4] = {
                DASHBOARD_SHORTCUT_TRIM,
                DASHBOARD_SHORTCUT_SERVO_VIEW,
                DASHBOARD_SHORTCUT_RATE_EXPO,
                DASHBOARD_SHORTCUT_MIXERS
            };
            model.dashboard.shortcuts[index] = DEFAULTS[index];
        }
    }
    if (model.dashboard.activeDashboard >= DASHBOARD_MAX_PAGES) {
        model.dashboard.activeDashboard = DASHBOARD_CLASSIC_PAGE_INDEX;
    }

    model.timer.throttleAutoStart = model.timerButtonStartChannel[0] >= 0;
    model.timer2.throttleAutoStart = model.timerButtonStartChannel[1] >= 0;
    return memcmp(&sanitizeBefore, &model, sizeof(model)) != 0;
}

}  // namespace

ModelValidationResult ModelValidation_normalize(ModelConfig &model) {
    bool changed = ThrottleCurveUtils_sanitizePower(model.throttleCurve);
    changed = RxBatteryCalibration::sanitize(model.rxBattery) || changed;
    changed = sanitizeModelExtensions(model) || changed;

    const char previousLastNameByte = model.name[sizeof(model.name) - 1];
    model.name[sizeof(model.name) - 1] = '\0';
    changed = previousLastNameByte != '\0' || changed;
    for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        const ChannelConfig &config = model.channels[channel];
        const bool sourceValid =
            config.source == SRC_NONE ||
            config.source == SRC_LOGICAL_MIX ||
            RadioInputMap_sourceToSlot(config.source) >= 0;
        const bool endpointsValid =
            config.minOut >= CRSF_CHANNEL_MIN &&
            config.maxOut <= CRSF_CHANNEL_MAX &&
            config.minOut < config.midOut &&
            config.midOut < config.maxOut;
        if (!sourceValid || !endpointsValid) {
            return MODEL_VALIDATION_INVALID;
        }
    }
    return changed ? MODEL_VALIDATION_NORMALIZED : MODEL_VALIDATION_VALID;
}
