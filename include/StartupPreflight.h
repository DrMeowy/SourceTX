#ifndef STARTUP_PREFLIGHT_H
#define STARTUP_PREFLIGHT_H

#include <stdint.h>

struct StartupPreflightSnapshot {
    bool modelReady = false;
    bool throttleMapped = false;
    // True only after the continuous control pipeline has published enough
    // fresh samples to distinguish live input from the one-shot boot primer.
    bool controlDataReady = false;
    bool throttleControlCentered = false;
    bool throttleOutputSafe = false;
    bool throttleSafe = false;
    bool throttleHoldSwitchActive = false;
    bool armSwitchActive = false;
    bool batteryPresent = false;
    bool batteryUsbOnly = false;
    bool batteryLow = false;
    bool batteryNeedsConfiguration = false;
    bool storageHealthy = true;
    bool readyToEnter = false;
    bool accepted = false;
    int throttlePercent = 0;
    uint8_t throttleOutputOffsetPercent = 0;
    float batteryVoltage = 0.0f;
    uint8_t stableProgressPercent = 0;
};

inline bool StartupPreflight_hasActionableThrottleFault(
    const StartupPreflightSnapshot &snapshot
) {
    return snapshot.controlDataReady && !snapshot.accepted &&
        !snapshot.throttleSafe;
}

void StartupPreflight_begin();
// Re-arm after model selection or routing changes, not live tuning.
void StartupPreflight_requireRecheck();
void StartupPreflight_update();
bool StartupPreflight_accept();
bool StartupPreflight_isAccepted();
StartupPreflightSnapshot StartupPreflight_snapshot();

#endif
