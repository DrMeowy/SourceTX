#ifndef FEEDBACK_CONTROLLER_H
#define FEEDBACK_CONTROLLER_H

#include "Types.h"

enum FeedbackEvent : uint8_t {
    FEEDBACK_EVENT_KEY = 0,
    FEEDBACK_EVENT_WARNING,
    FEEDBACK_EVENT_CRITICAL
};

struct FeedbackControllerSnapshot {
    bool hardwareAvailable = false;
    bool soundHardwareAvailable = false;
    bool vibrationHardwareAvailable = false;
    bool soundEnabled = true;
    uint8_t soundVolumePercent = 70;
    bool vibrationEnabled = true;
    uint8_t vibrationStrengthPercent = 70;
    bool keyFeedbackEnabled = true;
};

// Persistent policy and a stable future hardware-driver boundary. Requests are
// intentionally no-ops until buzzer/vibration pins are defined for production
// hardware; UI code will not need to change when those drivers are installed.
void FeedbackController_begin(const TransmitterSettings &settings);
void FeedbackController_configure(const TransmitterSettings &settings);
void FeedbackController_request(FeedbackEvent event);
void FeedbackController_update();
FeedbackControllerSnapshot FeedbackController_snapshot();

#endif
