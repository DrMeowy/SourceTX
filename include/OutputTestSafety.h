#ifndef OUTPUT_TEST_SAFETY_H
#define OUTPUT_TEST_SAFETY_H

#include <Arduino.h>

enum OutputTestSafetyState {
    OUTPUT_TEST_DISARMED = 0,
    OUTPUT_TEST_WAITING_FOR_NEUTRAL,
    OUTPUT_TEST_HOLDING_TO_ARM,
    OUTPUT_TEST_ARMED,
    OUTPUT_TEST_TIMED_OUT
};

struct OutputTestSafetySnapshot {
    OutputTestSafetyState state = OUTPUT_TEST_DISARMED;
    bool throttleNeutral = false;
    uint8_t holdProgressPercent = 0;
    uint32_t remainingMs = 0;
    bool outputOverrideAllowed = false;
};

void OutputTestSafety_begin();
void OutputTestSafety_requestArm(int throttlePercent);
void OutputTestSafety_cancel();
void OutputTestSafety_update(bool confirmationHeld, int throttlePercent);
void OutputTestSafety_noteActivity();
bool OutputTestSafety_isThrottleNeutral(int throttlePercent);
OutputTestSafetySnapshot OutputTestSafety_snapshot();

#endif
