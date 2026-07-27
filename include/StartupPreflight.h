#ifndef STARTUP_PREFLIGHT_H
#define STARTUP_PREFLIGHT_H

#include <stdint.h>

struct StartupPreflightSnapshot {
    bool modelReady = false;
    bool throttleMapped = false;
    bool throttleSafe = false;
    bool batteryPresent = false;
    bool batteryLow = false;
    bool storageHealthy = true;
    bool readyToEnter = false;
    bool accepted = false;
    int throttlePercent = 0;
    float batteryVoltage = 0.0f;
    uint8_t stableProgressPercent = 0;
};

void StartupPreflight_begin();
void StartupPreflight_update();
bool StartupPreflight_accept();
bool StartupPreflight_isAccepted();
StartupPreflightSnapshot StartupPreflight_snapshot();

#endif
