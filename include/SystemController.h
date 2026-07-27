#ifndef SYSTEM_CONTROLLER_H
#define SYSTEM_CONTROLLER_H

#include <stdint.h>

enum SystemControllerState {
    SYSTEM_CONTROLLER_BOOT = 0,
    SYSTEM_CONTROLLER_PREFLIGHT,
    SYSTEM_CONTROLLER_ACTIVE,
    SYSTEM_CONTROLLER_SAFE_HOLD,
    SYSTEM_CONTROLLER_MAINTENANCE,
    SYSTEM_CONTROLLER_FAULT,
    SYSTEM_CONTROLLER_ERROR
};

enum SystemControllerReason : uint32_t {
    SYSTEM_REASON_NONE = 0,
    SYSTEM_REASON_STARTUP_INHIBIT = 1U << 0,
    SYSTEM_REASON_FAULT_INHIBIT = 1U << 1,
    SYSTEM_REASON_THROTTLE_HOLD = 1U << 2,
    SYSTEM_REASON_LOW_MEMORY = 1U << 3,
    SYSTEM_REASON_PREFLIGHT = 1U << 4,
    SYSTEM_REASON_ERROR = 1U << 5,
    SYSTEM_REASON_MAINTENANCE = 1U << 6
};

struct SystemControllerSnapshot {
    SystemControllerState state = SYSTEM_CONTROLLER_BOOT;
    uint32_t reasons = 0;
};

void SystemController_begin();
void SystemController_update();
SystemControllerState SystemController_state();
SystemControllerSnapshot SystemController_snapshot();

#endif
