#ifndef FEEDBACK_HARDWARE_SETTINGS_H
#define FEEDBACK_HARDWARE_SETTINGS_H

#include <Arduino.h>

#include "VoiceAudioSettings.h"

enum SoundOutputMode : uint8_t {
    SOUND_OUTPUT_DISABLED = 0,
    SOUND_OUTPUT_TONE,
    SOUND_OUTPUT_DFPLAYER,
    SOUND_OUTPUT_I2S_VOICE
};

struct FeedbackHardwareSettings {
    SoundOutputMode soundOutputMode = SOUND_OUTPUT_DISABLED;
    int8_t soundPin = -1;
    bool soundActiveHigh = true;
    int8_t voiceRxPin = -1;
    int8_t voiceBclkPin = -1;
    int8_t voiceWordSelectPin = -1;
    int8_t voiceDataPin = -1;
    int8_t vibrationPin = -1;
    bool vibrationActiveHigh = true;
    VoiceAudioSettings voice;
};

FeedbackHardwareSettings FeedbackHardwareSettings_defaults();
void FeedbackHardwareSettings_sanitize(FeedbackHardwareSettings &settings);
bool FeedbackHardwareSettings_load(FeedbackHardwareSettings &out);
bool FeedbackHardwareSettings_save(const FeedbackHardwareSettings &settings);

#endif
