#include "FeedbackController.h"

#include <Arduino.h>

#include "Debug.h"
#include "Config.h"

namespace {

FeedbackControllerSnapshot state;
uint32_t activeUntilMs = 0;
uint8_t activePriority = 0;

uint8_t eventPriority(FeedbackEvent event) {
    if (event == FEEDBACK_EVENT_CRITICAL) return 3;
    if (event == FEEDBACK_EVENT_WARNING) return 2;
    return 1;
}

uint16_t eventDurationMs(FeedbackEvent event) {
    if (event == FEEDBACK_EVENT_CRITICAL) return 700;
    if (event == FEEDBACK_EVENT_WARNING) return 320;
    return 150;
}

[[maybe_unused]] uint16_t eventFrequencyHz(FeedbackEvent event) {
    if (event == FEEDBACK_EVENT_CRITICAL) return 2100;
    if (event == FEEDBACK_EVENT_WARNING) return 1500;
    return 2600;
}

void stopHardware() {
#if FEEDBACK_BUZZER_PIN >= 0
    noTone(FEEDBACK_BUZZER_PIN);
#endif
#if FEEDBACK_VIBRATION_PIN >= 0
    analogWrite(
        FEEDBACK_VIBRATION_PIN,
        FEEDBACK_VIBRATION_ACTIVE_HIGH ? 0 : 255
    );
#endif
}

}  // namespace

void FeedbackController_begin(const TransmitterSettings &settings) {
    state = FeedbackControllerSnapshot();
#if FEEDBACK_BUZZER_PIN >= 0
    pinMode(FEEDBACK_BUZZER_PIN, OUTPUT);
    state.soundHardwareAvailable = true;
#endif
#if FEEDBACK_VIBRATION_PIN >= 0
    // Set the output latch to the inactive level BEFORE switching to output
    // mode. For active-low motors, pinMode(OUTPUT) defaults LOW which would
    // briefly energize the motor.
    digitalWrite(
        FEEDBACK_VIBRATION_PIN,
        FEEDBACK_VIBRATION_ACTIVE_HIGH ? LOW : HIGH
    );
    pinMode(FEEDBACK_VIBRATION_PIN, OUTPUT);
    state.vibrationHardwareAvailable = true;
#endif
    state.hardwareAvailable =
        state.soundHardwareAvailable || state.vibrationHardwareAvailable;
    FeedbackController_configure(settings);
    stopHardware();
    DEBUG_PRINTF(
        "[SYSTEM] Feedback controller ready: sound %s, vibration %s\n",
        state.soundHardwareAvailable ? "ready" : "not fitted",
        state.vibrationHardwareAvailable ? "ready" : "not fitted"
    );
}

void FeedbackController_configure(const TransmitterSettings &settings) {
    state.soundEnabled = settings.soundEnabled;
    state.soundVolumePercent = constrain(settings.soundVolumePercent, 0, 100);
    state.vibrationEnabled = settings.vibrationEnabled;
    state.vibrationStrengthPercent = constrain(
        settings.vibrationStrengthPercent,
        0,
        100
    );
    state.keyFeedbackEnabled = settings.keyFeedbackEnabled;
}

void FeedbackController_request(FeedbackEvent event) {
    if (event == FEEDBACK_EVENT_KEY && !state.keyFeedbackEnabled) return;
    const bool sound = state.soundHardwareAvailable && state.soundEnabled;
    const bool vibration =
        state.vibrationHardwareAvailable && state.vibrationEnabled;
    if (!sound && !vibration) return;

    const uint8_t priority = eventPriority(event);
    if (activeUntilMs != 0 && millis() < activeUntilMs && priority < activePriority) {
        return;
    }
    const uint16_t durationMs = eventDurationMs(event);
    activePriority = priority;
    activeUntilMs = millis() + durationMs;
#if FEEDBACK_BUZZER_PIN >= 0
    if (sound) tone(FEEDBACK_BUZZER_PIN, eventFrequencyHz(event), durationMs);
#endif
#if FEEDBACK_VIBRATION_PIN >= 0
    if (vibration) {
        const uint8_t duty = (uint8_t)map(
            state.vibrationStrengthPercent,
            0,
            100,
            0,
            255
        );
        analogWrite(
            FEEDBACK_VIBRATION_PIN,
            FEEDBACK_VIBRATION_ACTIVE_HIGH ? duty : 255 - duty
        );
    }
#endif
}

void FeedbackController_update() {
    if (activeUntilMs == 0 || millis() < activeUntilMs) return;
    stopHardware();
    activeUntilMs = 0;
    activePriority = 0;
}

FeedbackControllerSnapshot FeedbackController_snapshot() {
    return state;
}
