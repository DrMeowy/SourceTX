#ifndef RUNTIME_SAFETY_H
#define RUNTIME_SAFETY_H

#include <stdint.h>

struct RuntimeSafetySnapshot {
    bool startupInhibit = true;
    bool faultInhibit = false;
    bool throttleHoldEnabled = false;
    bool throttleHoldActive = false;
    int8_t throttleHoldPercent = 0;
};

// Single authority for non-CRSF safety overrides. The CRSF task only reads
// the resulting override state and never performs its own safety branching.
void RuntimeSafety_begin();
void RuntimeSafety_setStartupInhibit(bool inhibited);
void RuntimeSafety_setFaultInhibit(bool inhibited);
void RuntimeSafety_configureThrottleHold(bool enabled, int8_t holdPercent);
void RuntimeSafety_setThrottleHoldActive(bool active);
bool RuntimeSafety_toggleThrottleHold();
RuntimeSafetySnapshot RuntimeSafety_snapshot();
bool RuntimeSafety_isThrottleOverrideActive();

// Applied after throttle shaping and before mixes/channel configuration.
uint16_t RuntimeSafety_applyThrottle(uint16_t throttleCrsf);

#endif
