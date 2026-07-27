#ifndef MODEL_SIGNAL_PROCESSOR_H
#define MODEL_SIGNAL_PROCESSOR_H

#include <Arduino.h>

#include "Types.h"

// Pure fixed-point model processing used by ChannelManager on core 0.
// Defaults are exact pass-through, with no allocation or shared state.
uint16_t ModelSignalProcessor_applyThrottleCurve(
    uint16_t throttleCrsf,
    const ThrottleCurveConfig &curve
);
uint16_t ModelSignalProcessor_applyBrakeAbs(
    uint16_t throttleCrsf,
    const BrakeAbsConfig &abs
);

uint16_t ModelSignalProcessor_applySteeringSpeed(
    uint16_t steeringCrsf,
    const SteeringSpeedConfig &speed
);

uint16_t ModelSignalProcessor_applyDriveProfile(
    uint16_t value,
    const DriveProfileSet &profiles,
    bool steering
);

void ModelSignalProcessor_applyMixes(
    uint16_t steeringCrsf,
    uint16_t throttleCrsf,
    const ModelConfig &model,
    uint16_t channelBaseValues[CRSF_CHANNEL_COUNT]
);

void ModelSignalProcessor_applyFourWheelSteer(
    uint16_t steeringCrsf,
    const FourWheelSteerConfig &config,
    uint16_t channelBaseValues[CRSF_CHANNEL_COUNT]
);

#endif
