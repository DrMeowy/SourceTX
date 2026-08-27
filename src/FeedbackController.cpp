#include "FeedbackController.h"

#include <Arduino.h>

#include "Debug.h"
#include "FeedbackHardwareSettings.h"
#include "HardwareProvisioningManager.h"
#include "ModelManager.h"
#include "StatusIndicatorController.h"
#include "VoiceAudioController.h"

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

uint16_t eventFrequencyHz(FeedbackEvent event) {
    if (event == FEEDBACK_EVENT_CRITICAL) return 2100;
    if (event == FEEDBACK_EVENT_WARNING) return 1500;
    return 2600;
}

bool inputUsesPin(int8_t gpio) {
    if (gpio < 0) return false;
    const RadioControlSettings controls =
        ModelManager_getRadioControlSettings();
    for (const RadioInputSlotSettings &input : controls.inputs) {
        if (input.gpio == gpio || input.secondaryGpio == gpio) return true;
    }
    return false;
}

void writeInactive(int8_t pin, bool activeHigh) {
    if (pin < 0) return;
    digitalWrite(pin, activeHigh ? LOW : HIGH);
}

void stopHardware() {
    if (state.hardware.soundOutputMode == SOUND_OUTPUT_TONE &&
        state.hardware.soundPin >= 0) {
        noTone(state.hardware.soundPin);
        writeInactive(
            state.hardware.soundPin,
            state.hardware.soundActiveHigh
        );
    }
    if (state.hardware.vibrationPin >= 0) {
        analogWrite(
            state.hardware.vibrationPin,
            state.hardware.vibrationActiveHigh ? 0 : 255
        );
    }
}

void releasePin(int8_t pin) {
    if (pin >= 0) pinMode(pin, INPUT);
}

void releaseHardware() {
    VoiceAudioController_configureHardware(
        SOUND_OUTPUT_DISABLED, -1, -1, -1, -1, -1);
    stopHardware();
    releasePin(state.hardware.soundPin);
    releasePin(state.hardware.voiceRxPin);
    releasePin(state.hardware.voiceBclkPin);
    releasePin(state.hardware.voiceWordSelectPin);
    releasePin(state.hardware.voiceDataPin);
    releasePin(state.hardware.vibrationPin);
}

bool pinAvailable(int8_t pin) {
    return pin >= 0 &&
        !HardwareProvisioningManager_isCoreOrCrsfPin(pin) &&
        !inputUsesPin(pin) &&
        !StatusIndicatorController_usesPin(pin);
}

}  // namespace

void FeedbackController_begin(const TransmitterSettings &settings) {
    state = FeedbackControllerSnapshot();
    FeedbackHardwareSettings hardware;
    if (!FeedbackHardwareSettings_load(hardware)) {
        hardware = FeedbackHardwareSettings_defaults();
    }
    state.voiceSettings = hardware.voice;
    VoiceAudioController_begin(state.voiceSettings);
    FeedbackController_configure(settings);
    FeedbackController_configureHardware(hardware);
    DEBUG_PRINTF(
        "[SYSTEM] Feedback controller ready: sound %s, voice %s, vibration %s\n",
        state.soundHardwareAvailable ? "ready" : "not configured",
        state.voiceHardwareAvailable ? "ready" : "not configured",
        state.vibrationHardwareAvailable ? "ready" : "not configured"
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
    VoiceAudioController_configurePolicy(
        state.voiceSettings,
        state.soundEnabled,
        state.soundVolumePercent
    );
}

void FeedbackController_configureVoice(const VoiceAudioSettings &settings) {
    state.voiceSettings = settings;
    VoiceAudioSettings_sanitize(state.voiceSettings);
    state.hardware.voice = state.voiceSettings;
    VoiceAudioController_configurePolicy(
        state.voiceSettings,
        state.soundEnabled,
        state.soundVolumePercent
    );
}

void FeedbackController_configureHardware(
    const FeedbackHardwareSettings &settings
) {
    releaseHardware();
    state.hardware = settings;
    FeedbackHardwareSettings_sanitize(state.hardware);
    state.voiceSettings = state.hardware.voice;
    VoiceAudioController_configurePolicy(
        state.voiceSettings,
        state.soundEnabled,
        state.soundVolumePercent
    );
    state.soundHardwareAvailable =
        state.hardware.soundOutputMode == SOUND_OUTPUT_TONE &&
        pinAvailable(state.hardware.soundPin);
    const bool dfPlayerAvailable =
        state.hardware.soundOutputMode == SOUND_OUTPUT_DFPLAYER &&
        pinAvailable(state.hardware.soundPin) &&
        pinAvailable(state.hardware.voiceRxPin) &&
        state.hardware.soundPin != state.hardware.voiceRxPin;
    const bool i2sVoiceAvailable =
        state.hardware.soundOutputMode == SOUND_OUTPUT_I2S_VOICE &&
        pinAvailable(state.hardware.voiceBclkPin) &&
        pinAvailable(state.hardware.voiceWordSelectPin) &&
        pinAvailable(state.hardware.voiceDataPin) &&
        state.hardware.voiceBclkPin != state.hardware.voiceWordSelectPin &&
        state.hardware.voiceBclkPin != state.hardware.voiceDataPin &&
        state.hardware.voiceWordSelectPin != state.hardware.voiceDataPin;
    state.voiceHardwareAvailable =
        dfPlayerAvailable || i2sVoiceAvailable;
    state.vibrationHardwareAvailable =
        pinAvailable(state.hardware.vibrationPin);
    state.hardwareAvailable =
        state.soundHardwareAvailable || state.voiceHardwareAvailable ||
        state.vibrationHardwareAvailable;
    activeUntilMs = 0;
    activePriority = 0;

    if (state.soundHardwareAvailable) {
        pinMode(state.hardware.soundPin, OUTPUT);
        writeInactive(
            state.hardware.soundPin,
            state.hardware.soundActiveHigh
        );
    }
    if (state.vibrationHardwareAvailable) {
        pinMode(state.hardware.vibrationPin, OUTPUT);
        analogWrite(
            state.hardware.vibrationPin,
            state.hardware.vibrationActiveHigh ? 0 : 255
        );
    }
    VoiceAudioController_configureHardware(
        state.voiceHardwareAvailable
            ? state.hardware.soundOutputMode : SOUND_OUTPUT_DISABLED,
        dfPlayerAvailable ? state.hardware.soundPin : -1,
        dfPlayerAvailable ? state.hardware.voiceRxPin : -1,
        i2sVoiceAvailable ? state.hardware.voiceBclkPin : -1,
        i2sVoiceAvailable ? state.hardware.voiceWordSelectPin : -1,
        i2sVoiceAvailable ? state.hardware.voiceDataPin : -1
    );
}

void FeedbackController_request(FeedbackEvent event) {
    if (event == FEEDBACK_EVENT_KEY && !state.keyFeedbackEnabled) return;
    if (event == FEEDBACK_EVENT_KEY && state.voiceHardwareAvailable) {
        VoiceAudioController_requestKey();
    }
    const bool sound = state.soundHardwareAvailable && state.soundEnabled;
    const bool vibration =
        state.vibrationHardwareAvailable && state.vibrationEnabled;
    if (!sound && !vibration) return;

    const uint8_t priority = eventPriority(event);
    if (activeUntilMs != 0 && millis() < activeUntilMs &&
        priority < activePriority) return;
    const uint16_t durationMs = eventDurationMs(event);
    activePriority = priority;
    activeUntilMs = millis() + durationMs;
    if (sound) {
        tone(
            state.hardware.soundPin,
            eventFrequencyHz(event),
            durationMs
        );
    }
    if (vibration) {
        const uint8_t duty = (uint8_t)map(
            state.vibrationStrengthPercent,
            0,
            100,
            0,
            255
        );
        analogWrite(
            state.hardware.vibrationPin,
            state.hardware.vibrationActiveHigh ? duty : 255 - duty
        );
    }
}

void FeedbackController_update() {
    VoiceAudioController_update();
    if (activeUntilMs == 0 || millis() < activeUntilMs) return;
    stopHardware();
    activeUntilMs = 0;
    activePriority = 0;
}

FeedbackControllerSnapshot FeedbackController_snapshot() {
    return state;
}

bool FeedbackController_usesPin(int8_t gpio) {
    if (gpio < 0) return false;
    return state.hardware.soundPin == gpio ||
        state.hardware.voiceRxPin == gpio ||
        state.hardware.voiceBclkPin == gpio ||
        state.hardware.voiceWordSelectPin == gpio ||
        state.hardware.voiceDataPin == gpio ||
        state.hardware.vibrationPin == gpio;
}

void FeedbackController_testAudio() {
    if (state.voiceHardwareAvailable) {
        VoiceAudioController_requestTest();
    } else if (state.soundHardwareAvailable) {
        const FeedbackEvent event = FEEDBACK_EVENT_WARNING;
        const uint16_t durationMs = eventDurationMs(event);
        activePriority = eventPriority(event);
        activeUntilMs = millis() + durationMs;
        tone(
            state.hardware.soundPin,
            eventFrequencyHz(event),
            durationMs
        );
    }
}
