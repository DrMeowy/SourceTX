#ifndef MODEL_SIGNAL_PROCESSOR_H
#define MODEL_SIGNAL_PROCESSOR_H

#include <Arduino.h>

#include "Types.h"

// Fixed-point model processing used by ChannelManager on core 0.
bool ModelSignalProcessor_configuresChannel(
    const ModelConfig &model,
    uint8_t channel
);

uint16_t ModelSignalProcessor_applyThrottleCurve(
    uint16_t throttleCrsf,
    const ThrottleCurveConfig &curve
);
uint16_t ModelSignalProcessor_applyBrakeAbs(
    uint16_t shapedThrottleCrsf,
    uint16_t physicalThrottleCrsf,
    const BrakeAbsConfig &abs
);
uint16_t ModelSignalProcessor_applyBrakeAbsProfessional(
    uint16_t shapedThrottleCrsf,
    uint16_t physicalThrottleCrsf,
    uint16_t steeringCrsf,
    const BrakeAbsConfig &abs,
    const BrakeAbsProfessionalConfig &professional
);

uint16_t ModelSignalProcessor_applySteeringSpeed(
    uint16_t steeringCrsf,
    const SteeringSpeedConfig &speed
);
uint16_t ModelSignalProcessor_applyThrottleSpeed(
    uint16_t throttleCrsf,
    const ThrottleSpeedConfig &speed
);
void ModelSignalProcessor_resetDynamicState();
// ChannelManager applies requested resets between complete frames.
void ModelSignalProcessor_requestDynamicReset();
void ModelSignalProcessor_serviceDynamicReset();

uint16_t ModelSignalProcessor_applyDriveProfile(
    uint16_t value,
    const DriveProfileSet &profiles,
    const uint8_t brakeRatePercent[DRIVE_PROFILE_COUNT],
    bool steering
);

void ModelSignalProcessor_applyMixes(
    uint16_t steeringCrsf,
    uint16_t throttleCrsf,
    const uint16_t inputCrsf[RADIO_INPUT_SLOT_COUNT],
    const ModelConfig &model,
    uint16_t channelBaseValues[CRSF_CHANNEL_COUNT]
);

void ModelSignalProcessor_applyFourWheelSteer(
    uint16_t steeringCrsf,
    const FourWheelSteerConfig &config,
    uint16_t channelBaseValues[CRSF_CHANNEL_COUNT]
);

void ModelSignalProcessor_applyGyroGain(
    const GyroGainConfig &config,
    const uint16_t inputCrsf[RADIO_INPUT_SLOT_COUNT],
    uint16_t channelBaseValues[CRSF_CHANNEL_COUNT]
);

void ModelSignalProcessor_applyDualEsc(
    uint16_t throttleCrsf,
    uint16_t steeringCrsf,
    const DualEscConfig &config,
    const uint16_t inputCrsf[RADIO_INPUT_SLOT_COUNT],
    uint16_t channelBaseValues[CRSF_CHANNEL_COUNT]
);

uint16_t ModelSignalProcessor_applyThrottlePunch(
    uint16_t throttleCrsf,
    const ThrottlePunchConfig &config
);

uint16_t ModelSignalProcessor_applyIdleUpAndCut(
    uint16_t throttleCrsf,
    const IdleUpConfig &idleUp,
    const EngineCutConfig &engineCut,
    const uint16_t inputCrsf[RADIO_INPUT_SLOT_COUNT]
);

uint16_t ModelSignalProcessor_applyDragBrake(
    uint16_t throttleCrsf,
    const NeutralDragBrakeConfig &config
);

uint16_t ModelSignalProcessor_applySpeedSteering(
    uint16_t steeringCrsf,
    const SpeedSteeringConfig &config,
    uint16_t currentSpeedKmH,
    bool speedValid
);

void ModelSignalProcessor_applyBrakeBias(
    uint16_t throttleCrsf,
    uint16_t steeringCrsf,
    const BrakeBiasConfig &config,
    uint16_t channelBaseValues[CRSF_CHANNEL_COUNT]
);

void ModelSignalProcessor_applyAuxControls(
    const AuxControlConfig &config,
    const uint16_t inputCrsf[RADIO_INPUT_SLOT_COUNT],
    uint16_t channelBaseValues[CRSF_CHANNEL_COUNT]
);

uint16_t ModelSignalProcessor_applyCruiseControl(
    uint16_t throttleCrsf,
    const CruiseControlConfig &config,
    const uint16_t inputCrsf[RADIO_INPUT_SLOT_COUNT]
);

uint16_t ModelSignalProcessor_applyThermalProtection(
    uint16_t throttleCrsf,
    const ThermalProtectionConfig &config,
    int16_t escTempC,
    int16_t motorTempC,
    uint16_t currentAmps,
    bool temperatureValid,
    bool currentValid
);

#endif
