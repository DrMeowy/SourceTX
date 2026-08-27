#ifndef VOICE_AUDIO_SETTINGS_H
#define VOICE_AUDIO_SETTINGS_H

#include <Arduino.h>

struct VoiceAudioSettings {
    bool systemAlertsEnabled = true;
    bool timerAnnouncementsEnabled = true;
    uint16_t telemetryIntervalSeconds = 0;
    bool modelConfirmationEnabled = true;
    bool startupPromptEnabled = true;
};

inline VoiceAudioSettings VoiceAudioSettings_defaults() {
    return VoiceAudioSettings();
}

inline void VoiceAudioSettings_sanitize(VoiceAudioSettings &settings) {
    if (settings.telemetryIntervalSeconds != 0 &&
        settings.telemetryIntervalSeconds != 30 &&
        settings.telemetryIntervalSeconds != 60 &&
        settings.telemetryIntervalSeconds != 120) {
        settings.telemetryIntervalSeconds = 0;
    }
}

#endif
