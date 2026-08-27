#include "RuntimeSafety.h"

#include <Arduino.h>

#include "ChannelValueUtils.h"
#include "Config.h"

namespace {

constexpr uint32_t STARTUP_INHIBIT_BIT = 1U << 0;
constexpr uint32_t HOLD_ENABLED_BIT = 1U << 1;
constexpr uint32_t HOLD_ACTIVE_BIT = 1U << 2;
constexpr uint32_t FAULT_INHIBIT_BIT = 1U << 3;
constexpr uint32_t RECEIVER_MATCH_INHIBIT_BIT = 1U << 4;
constexpr uint32_t MANAGEMENT_INHIBIT_BIT = 1U << 5;
constexpr uint32_t CONFIGURATION_INHIBIT_BIT = 1U << 6;
constexpr uint32_t HOLD_PERCENT_SHIFT = 8;
constexpr uint32_t HOLD_PERCENT_MASK = 0xFFU << HOLD_PERCENT_SHIFT;

uint32_t packedState = STARTUP_INHIBIT_BIT | RECEIVER_MATCH_INHIBIT_BIT;

uint32_t loadState() {
    return __atomic_load_n(&packedState, __ATOMIC_ACQUIRE);
}

void storeState(uint32_t value) {
    __atomic_store_n(&packedState, value, __ATOMIC_RELEASE);
}

uint32_t updateMaskedState(uint32_t clearMask, uint32_t setMask) {
    uint32_t expected = loadState();
    for (;;) {
        const uint32_t desired = (expected & ~clearMask) | setMask;
        if (__atomic_compare_exchange_n(
                &packedState,
                &expected,
                desired,
                false,
                __ATOMIC_ACQ_REL,
                __ATOMIC_ACQUIRE
            )) return desired;
    }
}

int8_t unpackPercent(uint32_t value) {
    return (int8_t)((value & HOLD_PERCENT_MASK) >> HOLD_PERCENT_SHIFT);
}

}  // namespace

void RuntimeSafety_begin() {
    storeState(STARTUP_INHIBIT_BIT | RECEIVER_MATCH_INHIBIT_BIT);
}

void RuntimeSafety_setStartupInhibit(bool inhibited) {
    updateMaskedState(
        STARTUP_INHIBIT_BIT,
        inhibited ? STARTUP_INHIBIT_BIT : 0
    );
}

void RuntimeSafety_setFaultInhibit(bool inhibited) {
    updateMaskedState(
        FAULT_INHIBIT_BIT,
        inhibited ? FAULT_INHIBIT_BIT : 0
    );
}

void RuntimeSafety_setReceiverMatchInhibit(bool inhibited) {
    updateMaskedState(
        RECEIVER_MATCH_INHIBIT_BIT,
        inhibited ? RECEIVER_MATCH_INHIBIT_BIT : 0
    );
}

void RuntimeSafety_setManagementInhibit(bool inhibited) {
    updateMaskedState(
        MANAGEMENT_INHIBIT_BIT,
        inhibited ? MANAGEMENT_INHIBIT_BIT : 0
    );
}

void RuntimeSafety_setConfigurationInhibit(bool inhibited) {
    updateMaskedState(
        CONFIGURATION_INHIBIT_BIT,
        inhibited ? CONFIGURATION_INHIBIT_BIT : 0
    );
}

void RuntimeSafety_configureThrottleHold(bool enabled, int8_t holdPercent) {
    holdPercent = (int8_t)constrain((int)holdPercent, -100, 100);
    const uint32_t setMask =
        (((uint32_t)(uint8_t)holdPercent) << HOLD_PERCENT_SHIFT) |
        (enabled ? HOLD_ENABLED_BIT : 0);
    updateMaskedState(
        HOLD_PERCENT_MASK | HOLD_ENABLED_BIT |
            (enabled ? 0 : HOLD_ACTIVE_BIT),
        setMask
    );
}

void RuntimeSafety_setThrottleHoldActive(bool active) {
    uint32_t expected = loadState();
    for (;;) {
        uint32_t desired = expected & ~HOLD_ACTIVE_BIT;
        if (active && (expected & HOLD_ENABLED_BIT)) {
            desired |= HOLD_ACTIVE_BIT;
        }
        if (__atomic_compare_exchange_n(
                &packedState,
                &expected,
                desired,
                false,
                __ATOMIC_ACQ_REL,
                __ATOMIC_ACQUIRE
            )) return;
    }
}

bool RuntimeSafety_toggleThrottleHold() {
    uint32_t expected = loadState();
    for (;;) {
        if (!(expected & HOLD_ENABLED_BIT)) return false;
        const uint32_t desired = expected ^ HOLD_ACTIVE_BIT;
        if (__atomic_compare_exchange_n(
                &packedState,
                &expected,
                desired,
                false,
                __ATOMIC_ACQ_REL,
                __ATOMIC_ACQUIRE
            )) return (desired & HOLD_ACTIVE_BIT) != 0;
    }
}

RuntimeSafetySnapshot RuntimeSafety_snapshot() {
    const uint32_t value = loadState();
    RuntimeSafetySnapshot result;
    result.startupInhibit = (value & STARTUP_INHIBIT_BIT) != 0;
    result.faultInhibit = (value & FAULT_INHIBIT_BIT) != 0;
    result.receiverMatchInhibit =
        (value & RECEIVER_MATCH_INHIBIT_BIT) != 0;
    result.managementInhibit = (value & MANAGEMENT_INHIBIT_BIT) != 0;
    result.configurationInhibit =
        (value & CONFIGURATION_INHIBIT_BIT) != 0;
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

bool RuntimeSafety_isControlInhibitActive() {
    return (loadState() & (STARTUP_INHIBIT_BIT | FAULT_INHIBIT_BIT)) != 0;
}

bool RuntimeSafety_isTransportInhibitActive() {
    return (loadState() & (
        STARTUP_INHIBIT_BIT |
        FAULT_INHIBIT_BIT |
        RECEIVER_MATCH_INHIBIT_BIT |
        MANAGEMENT_INHIBIT_BIT |
        CONFIGURATION_INHIBIT_BIT
    )) != 0;
}

uint16_t RuntimeSafety_applySteering(uint16_t steeringCrsf) {
    return RuntimeSafety_isControlInhibitActive()
        ? CRSF_CHANNEL_MID
        : steeringCrsf;
}

uint16_t RuntimeSafety_applyThrottle(uint16_t throttleCrsf) {
    const uint32_t value = loadState();
    if (value & (STARTUP_INHIBIT_BIT | FAULT_INHIBIT_BIT)) {
        return CRSF_CHANNEL_MID;
    }
    if ((value & (HOLD_ENABLED_BIT | HOLD_ACTIVE_BIT)) ==
        (HOLD_ENABLED_BIT | HOLD_ACTIVE_BIT)) {
        return ChannelValueUtils_fromSignedMeter(unpackPercent(value) * 10);
    }
    return throttleCrsf;
}
