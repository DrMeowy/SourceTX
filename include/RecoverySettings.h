#ifndef RECOVERY_SETTINGS_H
#define RECOVERY_SETTINGS_H

#include "Types.h"

struct RecoveryBatterySnapshot {
    bool sensorOk = false;
    float voltage = 0.0f;
    uint8_t percent = 0;
    bool installBlocked = false;
};

void RecoverySettings_begin();
UiThemeMode RecoverySettings_theme();
UiAccentColor RecoverySettings_accent();
uint8_t RecoverySettings_brightnessPercent();
RecoveryBatterySnapshot RecoverySettings_battery();

#endif
