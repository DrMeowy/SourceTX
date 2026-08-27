#include "HardwareProvisioningManager.h"

#include <Arduino.h>
#include <Preferences.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "HardwareGpioMap.h"
#include "RadioControlSettingsStore.h"
#include "RadioInputMap.h"
#include "SourceTxStorage.h"
#include "StorageHealth.h"

namespace {

constexpr char PREFIX[] = "SOURCETX_HW:";
constexpr uint8_t SCHEMA = 1;
constexpr uint32_t JOURNAL_MAGIC = 0x53544850UL;  // 'STHP'
constexpr char NAMESPACE[] = "rctx";
constexpr char JOURNAL_KEY[] = "hwPending";
CrsfHardwareSettings bootCrsf = CrsfHardwareSettings_defaults();

struct PendingProfile {
    uint32_t magic;
    uint8_t schema;
    HardwareProvisioningProfile profile;
    uint32_t checksum;
};

uint32_t checksumProfile(const HardwareProvisioningProfile &profile) {
    const uint8_t *bytes = reinterpret_cast<const uint8_t *>(&profile);
    uint32_t value = 2166136261UL;
    for (size_t index = 0; index < sizeof(profile); index++) {
        value ^= bytes[index];
        value *= 16777619UL;
    }
    return value;
}

bool fail(char *error, uint16_t capacity, const char *message) {
    if (error != nullptr && capacity > 0) snprintf(error, capacity, "%s", message);
    return false;
}

bool addPin(
    int8_t pin,
    const char *name,
    int8_t *pins,
    const char **names,
    uint8_t &count,
    char *error,
    uint16_t capacity
) {
    if (pin < 0) return true;
    for (uint8_t index = 0; index < count; index++) {
        if (pins[index] != pin) continue;
        if (error != nullptr && capacity > 0) {
            snprintf(error, capacity, "GPIO %d conflicts with %s and %s",
                pin, names[index], name);
        }
        return false;
    }
    pins[count] = pin;
    names[count] = name;
    count++;
    return true;
}

bool parseInteger(const char *text, int minimum, int maximum, int &out) {
    if (text == nullptr || *text == '\0') return false;
    char *end = nullptr;
    const long value = strtol(text, &end, 0);
    if (end == text || *end != '\0' || value < minimum || value > maximum) {
        return false;
    }
    out = (int)value;
    return true;
}

int8_t rolePin(
    const RadioControlSettings &radio,
    RadioInputFunction function
) {
    const int8_t slot = RadioInputMap_findFunction(radio, function);
    return slot >= 0 ? radio.inputs[slot].gpio : -1;
}

bool setRolePin(
    RadioControlSettings &radio,
    RadioInputFunction function,
    int8_t gpio
) {
    int8_t slot = RadioInputMap_findFunction(radio, function);
    if (gpio < 0) {
        if (slot >= 0) radio.inputs[slot] = RadioInputSlotSettings();
        return true;
    }
    if (!RadioInputMap_isAnalogCapableGpio(gpio)) return false;
    if (slot < 0) {
        for (uint8_t index = 0; index < RADIO_INPUT_SLOT_COUNT; index++) {
            if (radio.inputs[index].function == RADIO_INPUT_DISABLED &&
                radio.inputs[index].gpio < 0) {
                slot = (int8_t)index;
                break;
            }
        }
    }
    if (slot < 0) return false;
    radio.inputs[slot].gpio = gpio;
    radio.inputs[slot].secondaryGpio = -1;
    radio.inputs[slot].function = function;
    return true;
}

bool saveComponents(const HardwareProvisioningProfile &profile) {
    return CrsfHardwareSettings_save(profile.crsf) &&
        StatusIndicatorSettings_save(profile.status) &&
        FeedbackHardwareSettings_save(profile.feedback) &&
        RadioControlSettingsStore_save(profile.radio) &&
        CoreHardwareSettings_save(profile.core);
}

bool writeJournal(const HardwareProvisioningProfile &profile) {
    PendingProfile pending = {};
    pending.magic = JOURNAL_MAGIC;
    pending.schema = SCHEMA;
    pending.profile = profile;
#if defined(__GNUC__)
    __builtin_clear_padding(&pending.profile);
#endif
    pending.checksum = checksumProfile(pending.profile);
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(preferences, NAMESPACE, false)) {
        return false;
    }
    bool okay = preferences.putBytes(
        JOURNAL_KEY, &pending, sizeof(pending)) == sizeof(pending);
    PendingProfile verify = {};
    okay = okay && preferences.getBytes(
        JOURNAL_KEY, &verify, sizeof(verify)) == sizeof(verify) &&
        verify.magic == JOURNAL_MAGIC && verify.schema == SCHEMA &&
        verify.checksum == checksumProfile(verify.profile);
    preferences.end();
    return okay;
}

bool clearJournal() {
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(preferences, NAMESPACE, false)) {
        return false;
    }
    const bool okay = !preferences.isKey(JOURNAL_KEY) ||
        preferences.remove(JOURNAL_KEY);
    preferences.end();
    return okay;
}

bool recoverJournal() {
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(preferences, NAMESPACE, true)) {
        return false;
    }
    const bool present = preferences.isKey(JOURNAL_KEY);
    PendingProfile pending = {};
    const bool read = present &&
        preferences.getBytesLength(JOURNAL_KEY) == sizeof(pending) &&
        preferences.getBytes(JOURNAL_KEY, &pending, sizeof(pending)) ==
            sizeof(pending);
    preferences.end();
    if (!present) return true;
    char error[96] = {};
    const bool valid = read && pending.magic == JOURNAL_MAGIC &&
        pending.schema == SCHEMA &&
        pending.checksum == checksumProfile(pending.profile) &&
        HardwareProvisioningManager_validate(
            pending.profile, error, sizeof(error));
    if (!valid) {
        StorageHealth_noteValidationFailure();
        clearJournal();
        return false;
    }
    if (!saveComponents(pending.profile)) {
        StorageHealth_noteWriteFailure();
        return false;
    }
    StorageHealth_noteRecovery();
    return clearJournal();
}

bool setField(
    HardwareProvisioningProfile &profile,
    char *token,
    uint64_t &seen
) {
    char *separator = strchr(token, '=');
    if (separator == nullptr) return false;
    *separator = '\0';
    const char *key = token;
    const char *valueText = separator + 1;
    int value = 0;
    struct Field { const char *key; int minimum; int maximum; int8_t *target; uint8_t bit; };
    Field fields[] = {
        {"DISP_MOSI",-1,48,&profile.core.displayMosiPin,1},
        {"DISP_SCLK",-1,48,&profile.core.displaySclkPin,2},
        {"DISP_MISO",-1,48,&profile.core.displayMisoPin,3},
        {"DISP_CS",-1,48,&profile.core.displayCsPin,4},
        {"DISP_DC",-1,48,&profile.core.displayDcPin,5},
        {"DISP_RST",-1,48,&profile.core.displayResetPin,6},
        {"DISP_BL",-1,48,&profile.core.displayBacklightPin,7},
        {"I2C_SDA",-1,48,&profile.core.i2cSdaPin,8},
        {"I2C_SCL",-1,48,&profile.core.i2cSclPin,9},
        {"TOUCH_INT",-1,48,&profile.core.touchInterruptPin,10},
        {"TOUCH_RST",-1,48,&profile.core.touchResetPin,11},
        {"NAV_U",-1,48,&profile.core.navigationUpPin,14},
        {"NAV_D",-1,48,&profile.core.navigationDownPin,15},
        {"NAV_L",-1,48,&profile.core.navigationLeftPin,16},
        {"NAV_R",-1,48,&profile.core.navigationRightPin,17},
        {"NAV_OK",-1,48,&profile.core.navigationConfirmPin,18},
        {"CRSF",-1,48,&profile.crsf.crsfPin,21},
        {"STAT_MONO",-1,48,&profile.status.monoPin,23},
        {"STAT_R",-1,48,&profile.status.redPin,24},
        {"STAT_G",-1,48,&profile.status.greenPin,25},
        {"STAT_B",-1,48,&profile.status.bluePin,26},
        {"SND_PIN",-1,48,&profile.feedback.soundPin,29},
        {"VOICE_RX",-1,48,&profile.feedback.voiceRxPin,30},
        {"VIB_PIN",-1,48,&profile.feedback.vibrationPin,31},
        {"VOICE_BCLK",-1,48,&profile.feedback.voiceBclkPin,32},
        {"VOICE_WS",-1,48,&profile.feedback.voiceWordSelectPin,33},
        {"VOICE_DATA",-1,48,&profile.feedback.voiceDataPin,34}
    };
    for (Field &field : fields) {
        if (strcmp(key, field.key) != 0) continue;
        if (!parseInteger(valueText, field.minimum, field.maximum, value)) return false;
        *field.target = (int8_t)value;
        seen |= 1ULL << field.bit;
        return true;
    }
    struct ByteField { const char *key; int minimum; int maximum; uint8_t *target; uint8_t bit; };
    ByteField bytes[] = {
        {"TOUCH_ADDR",8,119,&profile.core.touchAddress,12},
        {"INA_ADDR",64,79,&profile.core.ina219Address,13},
        {"STAT_MODE",0,3,reinterpret_cast<uint8_t *>(&profile.status.mode),22},
        {"STAT_BRIGHT",0,100,&profile.status.brightnessPercent,27},
        {"SND_MODE",0,3,reinterpret_cast<uint8_t *>(&profile.feedback.soundOutputMode),28}
    };
    for (ByteField &field : bytes) {
        if (strcmp(key, field.key) != 0) continue;
        if (!parseInteger(valueText, field.minimum, field.maximum, value)) return false;
        *field.target = (uint8_t)value;
        seen |= 1ULL << field.bit;
        return true;
    }
    if (strcmp(key, "SCHEMA") == 0) {
        if (!parseInteger(valueText, SCHEMA, SCHEMA, value)) return false;
        seen |= 1ULL;
        return true;
    }
    if (strcmp(key, "STEER") == 0 || strcmp(key, "THROT") == 0) {
        if (!parseInteger(valueText, -1, 48, value)) return false;
        const bool steering = strcmp(key, "STEER") == 0;
        if (!setRolePin(profile.radio,
                steering ? RADIO_INPUT_STEERING : RADIO_INPUT_THROTTLE,
                (int8_t)value)) return false;
        seen |= 1ULL << (steering ? 19 : 20);
        return true;
    }
    return false;
}

void sendProfile(const HardwareProvisioningProfile &profile) {
    Serial.printf(
        "%sPROFILE:SCHEMA=1:DISP_MOSI=%d:DISP_SCLK=%d:DISP_MISO=%d:DISP_CS=%d:DISP_DC=%d:DISP_RST=%d:DISP_BL=%d:"
        "I2C_SDA=%d:I2C_SCL=%d:TOUCH_INT=%d:TOUCH_RST=%d:TOUCH_ADDR=%u:INA_ADDR=%u:"
        "NAV_U=%d:NAV_D=%d:NAV_L=%d:NAV_R=%d:NAV_OK=%d:STEER=%d:THROT=%d:CRSF=%d:"
        "STAT_MODE=%u:STAT_MONO=%d:STAT_R=%d:STAT_G=%d:STAT_B=%d:STAT_BRIGHT=%u:"
        "SND_MODE=%u:SND_PIN=%d:VOICE_RX=%d:VIB_PIN=%d:VOICE_BCLK=%d:VOICE_WS=%d:VOICE_DATA=%d\n",
        PREFIX,
        profile.core.displayMosiPin, profile.core.displaySclkPin,
        profile.core.displayMisoPin, profile.core.displayCsPin,
        profile.core.displayDcPin, profile.core.displayResetPin,
        profile.core.displayBacklightPin, profile.core.i2cSdaPin,
        profile.core.i2cSclPin, profile.core.touchInterruptPin,
        profile.core.touchResetPin, profile.core.touchAddress,
        profile.core.ina219Address, profile.core.navigationUpPin,
        profile.core.navigationDownPin, profile.core.navigationLeftPin,
        profile.core.navigationRightPin, profile.core.navigationConfirmPin,
        rolePin(profile.radio, RADIO_INPUT_STEERING),
        rolePin(profile.radio, RADIO_INPUT_THROTTLE), profile.crsf.crsfPin,
        (unsigned)profile.status.mode, profile.status.monoPin,
        profile.status.redPin, profile.status.greenPin, profile.status.bluePin,
        profile.status.brightnessPercent,
        (unsigned)profile.feedback.soundOutputMode, profile.feedback.soundPin,
        profile.feedback.voiceRxPin, profile.feedback.vibrationPin,
        profile.feedback.voiceBclkPin,
        profile.feedback.voiceWordSelectPin,
        profile.feedback.voiceDataPin
    );
}

}  // namespace

HardwareProvisioningProfile HardwareProvisioningManager_defaults() {
    HardwareProvisioningProfile profile = {};
    profile.core = CoreHardwareSettings_defaults();
    profile.crsf = CrsfHardwareSettings_defaults();
    profile.status = StatusIndicatorSettings_defaults();
    profile.feedback = FeedbackHardwareSettings_defaults();
    profile.radio = RadioControlSettingsStore_defaults();
    return profile;
}

bool HardwareProvisioningManager_load(HardwareProvisioningProfile &out) {
    out = HardwareProvisioningManager_defaults();
    CoreHardwareSettings_load(out.core);
    CrsfHardwareSettings_load(out.crsf);
    StatusIndicatorSettings_load(out.status);
    FeedbackHardwareSettings_load(out.feedback);
    RadioControlSettingsStore_load(out.radio);
    return true;
}

bool HardwareProvisioningManager_validate(
    const HardwareProvisioningProfile &profile,
    char *error,
    uint16_t errorCapacity
) {
    if (!CoreHardwareSettings_validate(profile.core, error, errorCapacity)) {
        return false;
    }
    if (!HardwareGpioMap_isSafePeripheralPin(profile.crsf.crsfPin)) {
        return fail(error, errorCapacity, "CRSF GPIO is unavailable or unsafe");
    }
    int8_t pins[48] = {};
    const char *names[48] = {};
    uint8_t count = 0;
    struct NamedPin { int8_t pin; const char *name; };
    const NamedPin corePins[] = {
        {profile.core.displayMosiPin,"display MOSI"}, {profile.core.displaySclkPin,"display clock"},
        {profile.core.displayMisoPin,"display MISO"}, {profile.core.displayCsPin,"display CS"},
        {profile.core.displayDcPin,"display DC"}, {profile.core.displayResetPin,"display reset"},
        {profile.core.displayBacklightPin,"display backlight"}, {profile.core.i2cSdaPin,"I2C SDA"},
        {profile.core.i2cSclPin,"I2C SCL"}, {profile.core.touchInterruptPin,"touch interrupt"},
        {profile.core.touchResetPin,"touch reset"}, {profile.core.navigationUpPin,"navigation up"},
        {profile.core.navigationDownPin,"navigation down"}, {profile.core.navigationLeftPin,"navigation left"},
        {profile.core.navigationRightPin,"navigation right"}, {profile.core.navigationConfirmPin,"navigation confirm"},
        {profile.crsf.crsfPin,"CRSF"}
    };
    for (const NamedPin &assignment : corePins) {
        if (!addPin(assignment.pin, assignment.name, pins, names, count, error, errorCapacity)) return false;
    }
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        const RadioInputSlotSettings &input = profile.radio.inputs[slot];
        if ((input.gpio >= 0 &&
             !HardwareGpioMap_isAssignableInput(input.gpio)) ||
            (input.secondaryGpio >= 0 &&
             !HardwareGpioMap_isAssignableInput(input.secondaryGpio)) ||
            (input.gpio >= 0 && input.function == RADIO_INPUT_DISABLED)) {
            return fail(error, errorCapacity, "A radio input assignment is invalid");
        }
        if (!RadioInputMap_isFunctionSupportedOnGpio(input.gpio, input.function)) {
            return fail(error, errorCapacity, "A radio input GPIO is not valid for its function");
        }
        if (!addPin(input.gpio, "radio input", pins, names, count, error, errorCapacity) ||
            !addPin(input.secondaryGpio, "radio input secondary", pins, names, count, error, errorCapacity)) return false;
    }
    const StatusIndicatorSettings &status = profile.status;
    if (status.mode > STATUS_INDICATOR_RGB_ADDRESSABLE ||
        status.brightnessPercent > 100) {
        return fail(error, errorCapacity, "Status indicator settings are invalid");
    }
    if (status.mode == STATUS_INDICATOR_MONO || status.mode == STATUS_INDICATOR_RGB_ADDRESSABLE) {
        if (!HardwareGpioMap_isSafePeripheralPin(status.monoPin) ||
            !addPin(status.monoPin,"status indicator",pins,names,count,error,errorCapacity)) return false;
    } else if (status.mode == STATUS_INDICATOR_RGB_PWM) {
        const int8_t statusPins[] = {status.redPin,status.greenPin,status.bluePin};
        for (int8_t pin : statusPins) {
            if (!HardwareGpioMap_isSafePeripheralPin(pin) ||
                !addPin(pin,"status RGB",pins,names,count,error,errorCapacity)) return false;
        }
    }
    const FeedbackHardwareSettings &feedback = profile.feedback;
    if (feedback.soundOutputMode > SOUND_OUTPUT_I2S_VOICE) {
        return fail(error, errorCapacity, "Audio output mode is invalid");
    }
    if (feedback.soundOutputMode == SOUND_OUTPUT_TONE ||
        feedback.soundOutputMode == SOUND_OUTPUT_DFPLAYER) {
        if (!HardwareGpioMap_isSafePeripheralPin(feedback.soundPin) ||
            !addPin(feedback.soundPin,"sound output",pins,names,count,error,errorCapacity)) return false;
    }
    if (feedback.soundOutputMode == SOUND_OUTPUT_DFPLAYER && feedback.voiceRxPin >= 0) {
        if (!HardwareGpioMap_isSafePeripheralPin(feedback.voiceRxPin) ||
            !addPin(feedback.voiceRxPin,"voice RX",pins,names,count,error,errorCapacity)) return false;
    }
    if (feedback.soundOutputMode == SOUND_OUTPUT_I2S_VOICE) {
        const NamedPin voicePins[] = {
            {feedback.voiceBclkPin, "voice BCLK"},
            {feedback.voiceWordSelectPin, "voice LRC"},
            {feedback.voiceDataPin, "voice DIN"}
        };
        for (const NamedPin &assignment : voicePins) {
            if (!HardwareGpioMap_isSafePeripheralPin(assignment.pin) ||
                !addPin(assignment.pin, assignment.name, pins, names, count,
                    error, errorCapacity)) return false;
        }
    }
    if (feedback.vibrationPin >= 0) {
        if (!HardwareGpioMap_isSafePeripheralPin(feedback.vibrationPin) ||
            !addPin(feedback.vibrationPin,"vibration",pins,names,count,error,errorCapacity)) return false;
    }
    return true;
}

bool HardwareProvisioningManager_save(
    const HardwareProvisioningProfile &profile
) {
    char error[96] = {};
    if (!HardwareProvisioningManager_validate(profile, error, sizeof(error)) ||
        !writeJournal(profile)) return false;
    if (!saveComponents(profile)) return false;
    return clearJournal();
}

bool HardwareProvisioningManager_begin() {
    SourceTxStorage_begin();
    const bool recovered = recoverJournal();
    const bool coreReady = CoreHardwareSettings_begin();
    bootCrsf = CrsfHardwareSettings_defaults();
    CrsfHardwareSettings_load(bootCrsf);
    return recovered && coreReady;
}

bool HardwareProvisioningManager_isCoreOrCrsfPin(int8_t gpio) {
    if (gpio < 0) return false;
    const CoreHardwareSettings &core = CoreHardwareSettings_current();
    const int8_t pins[] = {
        core.displayMosiPin, core.displaySclkPin, core.displayMisoPin,
        core.displayCsPin, core.displayDcPin, core.displayResetPin,
        core.displayBacklightPin, core.i2cSdaPin, core.i2cSclPin,
        core.touchInterruptPin, core.touchResetPin, core.navigationUpPin,
        core.navigationDownPin, core.navigationLeftPin,
        core.navigationRightPin, core.navigationConfirmPin, bootCrsf.crsfPin
    };
    for (int8_t pin : pins) {
        if (pin == gpio) return true;
    }
    return false;
}

bool HardwareProvisioningManager_handleSerialLine(char *line) {
    if (line == nullptr || strncmp(line, PREFIX, strlen(PREFIX)) != 0) {
        return false;
    }
    char *command = line + strlen(PREFIX);
    if (strcmp(command, "GET") == 0) {
        HardwareProvisioningProfile profile;
        HardwareProvisioningManager_load(profile);
        sendProfile(profile);
        return true;
    }
    constexpr char SET_PREFIX[] = "SET:";
    if (strncmp(command, SET_PREFIX, strlen(SET_PREFIX)) != 0) {
        Serial.printf("%sERR:Unknown hardware command\n", PREFIX);
        return true;
    }
    HardwareProvisioningProfile profile;
    HardwareProvisioningManager_load(profile);
    uint64_t seen = 0;
    char *context = nullptr;
    char *token = strtok_r(command + strlen(SET_PREFIX), ":", &context);
    while (token != nullptr) {
        if (!setField(profile, token, seen)) {
            Serial.printf("%sERR:Invalid or unknown setting\n", PREFIX);
            return true;
        }
        token = strtok_r(nullptr, ":", &context);
    }
    if ((seen & 0xFFFFFFFFULL) != 0xFFFFFFFFULL) {
        Serial.printf("%sERR:Incomplete hardware profile\n", PREFIX);
        return true;
    }
    char error[112] = {};
    if (!HardwareProvisioningManager_validate(profile, error, sizeof(error))) {
        Serial.printf("%sERR:%s\n", PREFIX, error);
        return true;
    }
    if (!HardwareProvisioningManager_save(profile)) {
        Serial.printf("%sERR:Verified storage write failed\n", PREFIX);
        return true;
    }
    Serial.printf("%sOK:SET:REBOOT\n", PREFIX);
    return true;
}
