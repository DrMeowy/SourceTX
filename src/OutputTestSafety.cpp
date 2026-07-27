#include "OutputTestSafety.h"

#include "Config.h"

static OutputTestSafetyState state = OUTPUT_TEST_DISARMED;
static bool throttleNeutral = false;
static unsigned long holdStartedMs = 0;
static unsigned long lastActivityMs = 0;

bool OutputTestSafety_isThrottleNeutral(int throttlePercent) {
    return abs(throttlePercent) <= OUTPUT_TEST_NEUTRAL_PERCENT;
}

void OutputTestSafety_begin() {
    state = OUTPUT_TEST_DISARMED;
    throttleNeutral = false;
    holdStartedMs = 0;
    lastActivityMs = 0;
}

void OutputTestSafety_requestArm(int throttlePercent) {
    throttleNeutral = OutputTestSafety_isThrottleNeutral(throttlePercent);
    holdStartedMs = 0;
    lastActivityMs = 0;
    state = throttleNeutral
        ? OUTPUT_TEST_HOLDING_TO_ARM
        : OUTPUT_TEST_WAITING_FOR_NEUTRAL;
}

void OutputTestSafety_cancel() {
    state = OUTPUT_TEST_DISARMED;
    holdStartedMs = 0;
    lastActivityMs = 0;
}

void OutputTestSafety_update(bool confirmationHeld, int throttlePercent) {
    const unsigned long now = millis();
    throttleNeutral = OutputTestSafety_isThrottleNeutral(throttlePercent);

    if (state == OUTPUT_TEST_WAITING_FOR_NEUTRAL) {
        if (!confirmationHeld) {
            OutputTestSafety_cancel();
            return;
        }
        if (throttleNeutral && confirmationHeld) {
            holdStartedMs = now;
            state = OUTPUT_TEST_HOLDING_TO_ARM;
        }
        return;
    }

    if (state == OUTPUT_TEST_HOLDING_TO_ARM) {
        if (!throttleNeutral) {
            holdStartedMs = 0;
            state = OUTPUT_TEST_WAITING_FOR_NEUTRAL;
            return;
        }

        if (!confirmationHeld) {
            OutputTestSafety_cancel();
            return;
        }

        if (holdStartedMs == 0) holdStartedMs = now;
        if (now - holdStartedMs >= OUTPUT_TEST_ARM_HOLD_MS) {
            state = OUTPUT_TEST_ARMED;
            lastActivityMs = now;
        }
        return;
    }

    if (state == OUTPUT_TEST_ARMED) {
        // Any physical throttle movement immediately removes permission.
        if (!throttleNeutral) {
            OutputTestSafety_cancel();
            return;
        }

        if (now - lastActivityMs >= OUTPUT_TEST_INACTIVITY_TIMEOUT_MS) {
            state = OUTPUT_TEST_TIMED_OUT;
        }
    }
}

void OutputTestSafety_noteActivity() {
    if (state == OUTPUT_TEST_ARMED) lastActivityMs = millis();
}

OutputTestSafetySnapshot OutputTestSafety_snapshot() {
    const unsigned long now = millis();
    OutputTestSafetySnapshot snapshot;
    snapshot.state = state;
    snapshot.throttleNeutral = throttleNeutral;

    if (state == OUTPUT_TEST_HOLDING_TO_ARM && holdStartedMs != 0) {
        const unsigned long heldMs = now - holdStartedMs;
        snapshot.holdProgressPercent = heldMs >= OUTPUT_TEST_ARM_HOLD_MS
            ? 100
            : (uint8_t)((heldMs * 100UL) / OUTPUT_TEST_ARM_HOLD_MS);
    }

    if (state == OUTPUT_TEST_ARMED) {
        const unsigned long elapsed = now - lastActivityMs;
        snapshot.remainingMs = elapsed >= OUTPUT_TEST_INACTIVITY_TIMEOUT_MS
            ? 0
            : OUTPUT_TEST_INACTIVITY_TIMEOUT_MS - elapsed;
    }

    snapshot.outputOverrideAllowed =
        OUTPUT_TEST_OVERRIDE_ENABLED && state == OUTPUT_TEST_ARMED;
    return snapshot;
}
