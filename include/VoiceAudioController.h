#ifndef VOICE_AUDIO_CONTROLLER_H
#define VOICE_AUDIO_CONTROLLER_H

#include "AlertCenter.h"
#include "EmbeddedVoiceDriver.h"
#include "FeedbackHardwareSettings.h"
#include "VoiceAudioSettings.h"

struct VoiceAudioControllerSnapshot {
    bool hardwareConfigured = false;
    bool ready = false;
    bool enabled = true;
    uint8_t queuedTracks = 0;
    uint16_t driverErrors = 0;
    VoiceAudioSettings settings;
};

void VoiceAudioController_begin(const VoiceAudioSettings &settings);
void VoiceAudioController_configurePolicy(
    const VoiceAudioSettings &settings,
    bool enabled,
    uint8_t volumePercent
);
void VoiceAudioController_configureHardware(
    SoundOutputMode mode,
    int8_t dfPlayerTxPin,
    int8_t dfPlayerRxPin,
    int8_t i2sBclkPin,
    int8_t i2sWordSelectPin,
    int8_t i2sDataPin
);
void VoiceAudioController_requestAlert(
    AlertId id,
    AlertSeverity severity
);
void VoiceAudioController_requestTest();
void VoiceAudioController_requestKey();
void VoiceAudioController_requestPrompt(
    EmbeddedVoiceClip clip,
    AlertSeverity severity = ALERT_SEVERITY_INFO
);
void VoiceAudioController_update();
VoiceAudioControllerSnapshot VoiceAudioController_snapshot();

#endif
