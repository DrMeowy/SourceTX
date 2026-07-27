#ifndef LEGACY_MODEL_STORAGE_H
#define LEGACY_MODEL_STORAGE_H

#include "Types.h"

// Exact combined throttle-curve payload used through model storage v13.
// Kept separate from runtime Types so v14 can safely store independent
// forward and brake/reverse curves without changing legacy record sizes.
struct ThrottleCurveConfigV13 {
    bool enabled;
    int8_t points[5];
};

struct RadioInputSlotSettingsV3 {
    int8_t gpio;
    RadioInputFunction function;
    int minimum;
    int center;
    int maximum;
    uint8_t deadZonePercent;
};

struct RadioControlSettingsV3 {
    RadioInputSlotSettingsV3 inputs[RADIO_INPUT_SLOT_COUNT];
};

struct ModelConfigV13 {
    char name[16];
    ChannelConfig channels[CRSF_CHANNEL_COUNT];
    StickCalibration calibration;
    uint8_t steeringDeadZonePercent;
    uint8_t throttleDeadZonePercent;
    FailsafeConfig failsafe;
    ThrottleCurveConfigV13 throttleCurve;
    ModelMixConfig mixes[MODEL_MIX_COUNT];
    ThrottleHoldConfig throttleHold;
    SteeringSpeedConfig steeringSpeed;
    ModelTimerConfig timer;
    bool inputAxesSwapped;
    BrakeAbsConfig brakeAbs;
    DriveProfileSet driveProfiles;
    FourWheelSteerConfig fourWheelSteer;
    char vehicleDescription[32];
    ModelTimerConfig timer2;
    ModelImageId imageId;
};

#endif
