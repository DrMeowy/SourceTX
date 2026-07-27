#include "RuntimeSafety.h"

#include <Arduino.h>

#include "Config.h"

namespace {

constexpr uint32_t STARTUP_INHIBIT_BIT = 1U << 0;
constexpr uint32_t HOLD_ENABLED_BIT = 1U << 1;
constexpr uint32_t HOLD_ACTIVE_BIT = 1U << 2;
constexpr uint32_t FAULT_INHIBIT_BIT = 1U << 3;
constexpr uint32_t HOLD_PERCENT_SHIFT = 8;
constexpr uint32_t HOLD_PERCENT_MASK = 0xFFU << HOLD_PERCENT_SHIFT;

uint32_t packedState = STARTUP_INHIBIT_BIT;

uint32_t loadState() {
    return __atomic_load_n(&packedState, __ATOMIC_ACQUIRE);
}

void storeState(uint32_t value) {
    __atomic_store_n(&packedState, value, __ATOMIC_RELEASE);
}

int8_t unpackPercent(uint32_t value) {
    return (int8_t)((value & HOLD_PERCENT_MASK) >> HOLD_PERCENT_SHIFT);
}

uint16_t percentToCrsf(int percent) {
    percent = constrain(percent, -100, 100);
    if (percent >= 0) {
        return map(percent, 0, 100, CRSF_CHANNEL_MID, CRSF_CHANNEL_MAX);
    }
    return map(percent, -100, 0, CRSF_CHANNEL_MIN, CRSF_CHANNEL_MID);
}

}  // namespace

void RuntimeSafety_begin() {
    storeState(STARTUP_INHIBIT_BIT);
}

void RuntimeSafety_setStartupInhibit(bool inhibited) {
    uint32_t value = loadState();
    if (inhibited) value |= STARTUP_INHIBIT_BIT;
    else value &= ~STARTUP_INHIBIT_BIT;
    storeState(value);
}

void RuntimeSafety_setFaultInhibit(bool inhibited) {
    uint32_t value = loadState();
    if (inhibited) value |= FAULT_INHIBIT_BIT;
    else value &= ~FAULT_INHIBIT_BIT;
    storeState(value);
}

void RuntimeSafety_configureThrottleHold(bool enabled, int8_t holdPercent) {
    holdPercent = (int8_t)constrain((int)holdPercent, -100, 100);
    uint32_t value = loadState();
    value &= ~HOLD_PERCENT_MASK;
    value |= ((uint32_t)(uint8_t)holdPercent) << HOLD_PERCENT_SHIFT;
    if (enabled) {
        value |= HOLD_ENABLED_BIT;
    } else {
        value &= ~(HOLD_ENABLED_BIT | HOLD_ACTIVE_BIT);
    }
    storeState(value);
}

void RuntimeSafety_setThrottleHoldActive(bool active) {
    uint32_t value = loadState();
    if (active && (value & HOLD_ENABLED_BIT)) value |= HOLD_ACTIVE_BIT;
    else value &= ~HOLD_ACTIVE_BIT;
    storeState(value);
}

bool RuntimeSafety_toggleThrottleHold() {
    uint32_t value = loadState();
    if (!(value & HOLD_ENABLED_BIT)) return false;
    value ^= HOLD_ACTIVE_BIT;
    storeState(value);
    return (value & HOLD_ACTIVE_BIT) != 0;
}

RuntimeSafetySnapshot RuntimeSafety_snapshot() {
    const uint32_t value = loadState();
    RuntimeSafetySnapshot result;
    result.startupInhibit = (value & STARTUP_INHIBIT_BIT) != 0;
    result.faultInhibit = (value & FAULT_INHIBIT_BIT) != 0;
    result.throttleHoldEnabled = (value & HOLD_ENABLED_BIT) != 0;
    result.throttleHoldActive = (value & HOLD_ACTIVE_BIT) != 0;
    result.throttleHoldPercent = unpackPercent(value);
    return result;
}

bool RuntimeSafety_isThrottleOverrideActive() {
    const uint32_t value = loadState();
    if (value & (STARTUP_INHIBIT_BIT | FAULT_INHIBIT_BIT)) return true;
    return (value & (HOLD_ENABLED_BIT | HOLD_ACTIVE_BIT)) ==
        (HOLD_ENABLED_BIT | HOLD_ACTIVE_BIT);
}

uint16_t RuntimeSafety_applyThrottle(uint16_t throttleCrsf) {
    const uint32_t value = loadState();
    if (value & (STARTUP_INHIBIT_BIT | FAULT_INHIBIT_BIT)) {
        return CRSF_CHANNEL_MID;
    }
    if ((value & (HOLD_ENABLED_BIT | HOLD_ACTIVE_BIT)) ==
        (HOLD_ENABLED_BIT | HOLD_ACTIVE_BIT)) {
        return percentToCrsf(unpackPercent(value));
    }
    return throttleCrsf;
}
