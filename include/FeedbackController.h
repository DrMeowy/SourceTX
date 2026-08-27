#ifndef FEEDBACK_CONTROLLER_H
#define FEEDBACK_CONTROLLER_H

#include "Types.h"
#include "FeedbackHardwareSettings.h"
#include "VoiceAudioSettings.h"

enum FeedbackEvent : uint8_t {
    FEEDBACK_EVENT_KEY = 0,
    FEEDBACK_EVENT_WARNING,
    FEEDBACK_EVENT_CRITICAL
};

struct FeedbackControllerSnapshot {
    bool hardwareAvailable = false;
    bool soundHardwareAvailable = false;
    bool voiceHardwareAvailable = false;
    bool vibrationHardwareAvailable = false;
    bool soundEnabled = true;
    uint8_t soundVolumePercent = 70;
    bool vibrationEnabled = true;
    uint8_t vibrationStrengthPercent = 70;
    bool keyFeedbackEnabled = true;
    FeedbackHardwareSettings hardware;
    VoiceAudioSettings voiceSettings;
};

// Feedback requests do nothing until buzzer/vibration pins are configured.
void FeedbackController_begin(const TransmitterSettings &settings);
void FeedbackController_configure(const TransmitterSettings &settings);
void FeedbackController_configureHardware(
    const FeedbackHardwareSettings &settings
);
void FeedbackController_configureVoice(const VoiceAudioSettings &settings);
void FeedbackController_request(FeedbackEvent event);
void FeedbackController_update();
FeedbackControllerSnapshot FeedbackController_snapshot();
bool FeedbackController_usesPin(int8_t gpio);
void FeedbackController_testAudio();

#endif
