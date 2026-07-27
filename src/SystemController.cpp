#include "SystemController.h"

#include <Arduino.h>

#include "Config.h"
#include "Debug.h"
#include "RuntimeSafety.h"
#include "SharedState.h"
#include "StartupPreflight.h"
#include "RuntimeSupervisor.h"

namespace {

SystemControllerState currentState = SYSTEM_CONTROLLER_BOOT;
SystemControllerSnapshot snapshot;
uint32_t lastUpdateMs = 0;

void recomputeSnapshot() {
    const RuntimeSafetySnapshot safety = RuntimeSafety_snapshot();
    const RuntimeSupervisorSnapshot supervisor = RuntimeSupervisor_snapshot();
    const StartupPreflightSnapshot preflight = StartupPreflight_snapshot();
    uint32_t reasons = 0;

    if (safety.startupInhibit) reasons |= SYSTEM_REASON_STARTUP_INHIBIT;
    if (safety.faultInhibit) reasons |= SYSTEM_REASON_FAULT_INHIBIT;
    if (safety.throttleHoldActive) reasons |= SYSTEM_REASON_THROTTLE_HOLD;
    if (supervisor.lowMemoryWarning) reasons |= SYSTEM_REASON_LOW_MEMORY;
    if (!preflight.accepted) reasons |= SYSTEM_REASON_PREFLIGHT;

    const SystemMode mode = SharedState_getSystemMode();
    if (mode == SYSTEM_MODE_ERROR) {
        reasons |= SYSTEM_REASON_ERROR;
    } else if (mode == SYSTEM_MODE_MAINTENANCE) {
        reasons |= SYSTEM_REASON_MAINTENANCE;
    }

    snapshot.reasons = reasons;

    if (mode == SYSTEM_MODE_ERROR) {
        currentState = SYSTEM_CONTROLLER_ERROR;
    } else if (mode == SYSTEM_MODE_MAINTENANCE) {
        currentState = SYSTEM_CONTROLLER_MAINTENANCE;
    } else if (safety.faultInhibit) {
        currentState = SYSTEM_CONTROLLER_FAULT;
    } else if (!preflight.accepted) {
        currentState = SYSTEM_CONTROLLER_PREFLIGHT;
    } else if (safety.throttleHoldActive || safety.startupInhibit) {
        currentState = SYSTEM_CONTROLLER_SAFE_HOLD;
    } else {
        currentState = SYSTEM_CONTROLLER_ACTIVE;
    }

    snapshot.state = currentState;
}

}  // namespace

void SystemController_begin() {
    currentState = SYSTEM_CONTROLLER_BOOT;
    snapshot = SystemControllerSnapshot();
    lastUpdateMs = 0;
    DEBUG_PRINTLN("[SYSTEM] SystemController ready");
}

void SystemController_update() {
    const uint32_t now = millis();
    if (lastUpdateMs != 0 && now - lastUpdateMs < 100) return;
    lastUpdateMs = now;
    recomputeSnapshot();
}

SystemControllerState SystemController_state() {
    return currentState;
}

SystemControllerSnapshot SystemController_snapshot() {
    return snapshot;
}
