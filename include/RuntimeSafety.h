#ifndef RUNTIME_SAFETY_H
#define RUNTIME_SAFETY_H

#include <stdint.h>

struct RuntimeSafetySnapshot {
    bool startupInhibit = true;
    bool faultInhibit = false;
    // Receiver matching is a transport-only interlock. Local input sampling
    // and channel monitors remain live while neutral CRSF frames are sent.
    bool receiverMatchInhibit = true;
    bool managementInhibit = false;
    bool configurationInhibit = false;
    bool throttleHoldEnabled = false;
    bool throttleHoldActive = false;
    int8_t throttleHoldPercent = 0;
};

// Runtime output interlocks consumed by the CRSF task.
void RuntimeSafety_begin();
void RuntimeSafety_setStartupInhibit(bool inhibited);
void RuntimeSafety_setFaultInhibit(bool inhibited);
void RuntimeSafety_setReceiverMatchInhibit(bool inhibited);
// Transport gate for link-affecting CRSF parameter changes.
void RuntimeSafety_setManagementInhibit(bool inhibited);
// Held while GPIO ownership, the global input map, or per-model routing is being persisted/published. The
// fresh preflight gate takes over before this short transaction gate is released.
void RuntimeSafety_setConfigurationInhibit(bool inhibited);
void RuntimeSafety_configureThrottleHold(bool enabled, int8_t holdPercent);
void RuntimeSafety_setThrottleHoldActive(bool active);
bool RuntimeSafety_toggleThrottleHold();
RuntimeSafetySnapshot RuntimeSafety_snapshot();
bool RuntimeSafety_isControlInhibitActive();
// Includes receiver-match and configuration gates.
bool RuntimeSafety_isTransportInhibitActive();
bool RuntimeSafety_isThrottleOverrideActive();

// Applied after axis shaping and before mixes/channel configuration.
uint16_t RuntimeSafety_applySteering(uint16_t steeringCrsf);
uint16_t RuntimeSafety_applyThrottle(uint16_t throttleCrsf);

#endif
