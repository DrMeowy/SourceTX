#include "FeedbackHardwareSettings.h"

#include "HardwareGpioMap.h"
#include "SettingsRecordStore.h"

namespace {

constexpr uint32_t MAGIC = 0x53544642UL;
constexpr uint8_t VERSION = 4;
constexpr char NAMESPACE[] = "rctx";
constexpr char KEY[] = "feedbackHw";

struct LegacySettingsV1 {
    int8_t soundPin = -1;
    bool soundActiveHigh = true;
    int8_t vibrationPin = -1;
    bool vibrationActiveHigh = true;
};

struct LegacySettingsV2 {
    SoundOutputMode soundOutputMode = SOUND_OUTPUT_DISABLED;
    int8_t soundPin = -1;
    bool soundActiveHigh = true;
    int8_t voiceRxPin = -1;
    int8_t vibrationPin = -1;
    bool vibrationActiveHigh = true;
};

struct LegacySettingsV3 {
    SoundOutputMode soundOutputMode = SOUND_OUTPUT_DISABLED;
    int8_t soundPin = -1;
    bool soundActiveHigh = true;
    int8_t voiceRxPin = -1;
    int8_t vibrationPin = -1;
    bool vibrationActiveHigh = true;
    VoiceAudioSettings voice;
};

using StoredSettings = SettingsRecord<FeedbackHardwareSettings>;
using StoredSettingsV1 = SettingsRecord<LegacySettingsV1>;
using StoredSettingsV2 = SettingsRecord<LegacySettingsV2>;
using StoredSettingsV3 = SettingsRecord<LegacySettingsV3>;

static_assert(sizeof(LegacySettingsV1) == 4, "feedback schema-1 layout");
static_assert(sizeof(StoredSettingsV1) == 16, "feedback schema-1 record");
static_assert(sizeof(LegacySettingsV2) == 6, "feedback schema-2 layout");
static_assert(sizeof(StoredSettingsV2) == 16, "feedback schema-2 record");
static_assert(sizeof(LegacySettingsV3) == 12, "feedback schema-3 layout");
static_assert(sizeof(StoredSettingsV3) == 24, "feedback schema-3 record");
static_assert(sizeof(FeedbackHardwareSettings) == 16,
    "feedback schema-4 layout");
static_assert(sizeof(StoredSettings) == 28, "feedback schema-4 record");

bool validPin(int8_t pin) {
    return pin == -1 || HardwareGpioMap_isSafePeripheralPin(pin);
}

}  // namespace

FeedbackHardwareSettings FeedbackHardwareSettings_defaults() {
    return FeedbackHardwareSettings();
}

void FeedbackHardwareSettings_sanitize(FeedbackHardwareSettings &settings) {
    if (settings.soundOutputMode > SOUND_OUTPUT_I2S_VOICE) {
        settings.soundOutputMode = SOUND_OUTPUT_DISABLED;
    }
    if (!validPin(settings.soundPin)) settings.soundPin = -1;
    if (settings.voiceRxPin != -1 &&
        !HardwareGpioMap_isSafePeripheralPin(settings.voiceRxPin)) {
        settings.voiceRxPin = -1;
    }
    if (!validPin(settings.vibrationPin)) settings.vibrationPin = -1;
    if (!validPin(settings.voiceBclkPin)) settings.voiceBclkPin = -1;
    if (!validPin(settings.voiceWordSelectPin)) {
        settings.voiceWordSelectPin = -1;
    }
    if (!validPin(settings.voiceDataPin)) settings.voiceDataPin = -1;
    if (settings.soundOutputMode == SOUND_OUTPUT_DISABLED) {
        settings.soundPin = -1;
        settings.voiceRxPin = -1;
        settings.voiceBclkPin = -1;
        settings.voiceWordSelectPin = -1;
        settings.voiceDataPin = -1;
    } else if (settings.soundOutputMode == SOUND_OUTPUT_I2S_VOICE) {
        settings.soundPin = -1;
        settings.voiceRxPin = -1;
    } else {
        settings.voiceBclkPin = -1;
        settings.voiceWordSelectPin = -1;
        settings.voiceDataPin = -1;
    }
    if (settings.soundOutputMode != SOUND_OUTPUT_DFPLAYER) {
        settings.voiceRxPin = -1;
    }
    if (settings.soundPin >= 0 && settings.soundPin == settings.voiceRxPin) {
        settings.voiceRxPin = -1;
    }
    if (settings.soundPin >= 0 && settings.soundPin == settings.vibrationPin) {
        settings.vibrationPin = -1;
    }
    if (settings.voiceRxPin >= 0 &&
        settings.voiceRxPin == settings.vibrationPin) {
        settings.vibrationPin = -1;
    }
    int8_t *i2sPins[] = {
        &settings.voiceBclkPin,
        &settings.voiceWordSelectPin,
        &settings.voiceDataPin
    };
    for (uint8_t index = 0; index < 3; index++) {
        if (*i2sPins[index] == settings.vibrationPin) {
            settings.vibrationPin = -1;
        }
        for (uint8_t other = 0; other < index; other++) {
            if (*i2sPins[index] >= 0 &&
                *i2sPins[index] == *i2sPins[other]) {
                *i2sPins[index] = -1;
            }
        }
    }
    VoiceAudioSettings_sanitize(settings.voice);
}

bool FeedbackHardwareSettings_load(FeedbackHardwareSettings &out) {
    bool loaded = SettingsRecordStore_load(
        NAMESPACE, KEY, MAGIC, VERSION, out);
    bool migrated = false;
    if (!loaded) {
        LegacySettingsV3 legacy;
        loaded = SettingsRecordStore_load(
            NAMESPACE, KEY, MAGIC, 3, legacy);
        if (loaded) {
            migrated = true;
            out = FeedbackHardwareSettings_defaults();
            out.soundOutputMode = legacy.soundOutputMode;
            out.soundPin = legacy.soundPin;
            out.soundActiveHigh = legacy.soundActiveHigh;
            out.voiceRxPin = legacy.voiceRxPin;
            out.vibrationPin = legacy.vibrationPin;
            out.vibrationActiveHigh = legacy.vibrationActiveHigh;
            out.voice = legacy.voice;
        }
    }
    if (!loaded) {
        LegacySettingsV2 legacy;
        loaded = SettingsRecordStore_load(
            NAMESPACE, KEY, MAGIC, 2, legacy);
        if (loaded) {
            migrated = true;
            out = FeedbackHardwareSettings_defaults();
            out.soundOutputMode = legacy.soundOutputMode;
            out.soundPin = legacy.soundPin;
            out.soundActiveHigh = legacy.soundActiveHigh;
            out.voiceRxPin = legacy.voiceRxPin;
            out.vibrationPin = legacy.vibrationPin;
            out.vibrationActiveHigh = legacy.vibrationActiveHigh;
        }
    }
    if (!loaded) {
        LegacySettingsV1 legacy;
        loaded = SettingsRecordStore_load(
            NAMESPACE, KEY, MAGIC, 1, legacy);
        if (loaded) {
            migrated = true;
            out = FeedbackHardwareSettings_defaults();
            out.soundPin = legacy.soundPin;
            out.soundActiveHigh = legacy.soundActiveHigh;
            out.vibrationPin = legacy.vibrationPin;
            out.vibrationActiveHigh = legacy.vibrationActiveHigh;
            out.soundOutputMode = out.soundPin >= 0
                ? SOUND_OUTPUT_TONE : SOUND_OUTPUT_DISABLED;
        }
    }
    if (!loaded) return false;
    FeedbackHardwareSettings_sanitize(out);
    if (migrated) FeedbackHardwareSettings_save(out);
    return true;
}

bool FeedbackHardwareSettings_save(const FeedbackHardwareSettings &settings) {
    FeedbackHardwareSettings sanitized = settings;
    FeedbackHardwareSettings_sanitize(sanitized);
    return SettingsRecordStore_save(
        NAMESPACE, KEY, MAGIC, VERSION, sanitized);
}
