#include "CoreHardwareSettings.h"

#include <Preferences.h>
#include <stdio.h>
#include <string.h>

#include "HardwareGpioMap.h"
#include "SourceTxStorage.h"
#include "StorageHealth.h"

namespace {

constexpr uint32_t MAGIC = 0x53544857UL;  // 'STHW'
constexpr uint8_t VERSION = 1;
constexpr char NAMESPACE[] = "rctx";
constexpr char PRIMARY_KEY[] = "coreHw";
constexpr char BACKUP_KEY[] = "coreHwB";

struct StoredSettings {
    uint32_t magic;
    uint8_t version;
    CoreHardwareSettings payload;
    uint32_t checksum;
};

CoreHardwareSettings active;
bool activeReady = false;

uint32_t checksum(const CoreHardwareSettings &settings) {
    const uint8_t *bytes = reinterpret_cast<const uint8_t *>(&settings);
    uint32_t value = 2166136261UL;
    for (size_t index = 0; index < sizeof(settings); index++) {
        value ^= bytes[index];
        value *= 16777619UL;
    }
    return value;
}

bool validStored(const StoredSettings &stored) {
    return stored.magic == MAGIC && stored.version == VERSION &&
        stored.checksum == checksum(stored.payload) &&
        CoreHardwareSettings_validate(stored.payload, nullptr, 0);
}

bool readKey(
    Preferences &preferences,
    const char *key,
    CoreHardwareSettings &out
) {
    if (preferences.getBytesLength(key) != sizeof(StoredSettings)) return false;
    StoredSettings stored = {};
    if (preferences.getBytes(key, &stored, sizeof(stored)) != sizeof(stored) ||
        !validStored(stored)) return false;
    out = stored.payload;
    return true;
}

bool fail(char *error, uint16_t capacity, const char *message) {
    if (error != nullptr && capacity > 0) {
        snprintf(error, capacity, "%s", message);
    }
    return false;
}

bool addUnique(
    int8_t pin,
    const char *name,
    int8_t *pins,
    const char **names,
    uint8_t &count,
    char *error,
    uint16_t errorCapacity
) {
    if (pin < 0) return true;
    for (uint8_t index = 0; index < count; index++) {
        if (pins[index] != pin) continue;
        if (error != nullptr && errorCapacity > 0) {
            snprintf(
                error,
                errorCapacity,
                "GPIO %d is assigned to both %s and %s",
                pin,
                names[index],
                name
            );
        }
        return false;
    }
    pins[count] = pin;
    names[count] = name;
    count++;
    return true;
}

}  // namespace

CoreHardwareSettings CoreHardwareSettings_defaults() {
    return CoreHardwareSettings();
}

bool CoreHardwareSettings_validate(
    const CoreHardwareSettings &settings,
    char *error,
    uint16_t errorCapacity
) {
    const int8_t requiredOutputs[] = {
        settings.displayMosiPin,
        settings.displaySclkPin,
        settings.displayCsPin,
        settings.displayDcPin,
        settings.displayResetPin,
        settings.displayBacklightPin,
        settings.i2cSdaPin,
        settings.i2cSclPin,
        settings.touchResetPin
    };
    for (int8_t pin : requiredOutputs) {
        if (!HardwareGpioMap_isSafePeripheralPin(pin)) {
            return fail(error, errorCapacity, "A required peripheral GPIO is unavailable or unsafe");
        }
    }
    if (settings.displayMisoPin >= 0 &&
        !HardwareGpioMap_isSafePeripheralPin(settings.displayMisoPin)) {
        return fail(error, errorCapacity, "Display MISO GPIO is unavailable or unsafe");
    }
    const int8_t requiredInputs[] = {
        settings.touchInterruptPin,
        settings.navigationUpPin,
        settings.navigationDownPin,
        settings.navigationLeftPin,
        settings.navigationRightPin,
        settings.navigationConfirmPin
    };
    for (int8_t pin : requiredInputs) {
        if (!HardwareGpioMap_isSafePeripheralPin(pin)) {
            return fail(error, errorCapacity, "A required input GPIO is unavailable or unsafe");
        }
    }
    if (settings.touchAddress < 0x08 || settings.touchAddress > 0x77 ||
        settings.ina219Address < 0x40 || settings.ina219Address > 0x4F ||
        settings.touchAddress == settings.ina219Address) {
        return fail(error, errorCapacity, "Touch or INA219 I2C address is invalid");
    }

    int8_t pins[20] = {};
    const char *names[20] = {};
    uint8_t count = 0;
    struct NamedPin { int8_t pin; const char *name; };
    const NamedPin assignments[] = {
        {settings.displayMosiPin, "display MOSI"},
        {settings.displaySclkPin, "display clock"},
        {settings.displayMisoPin, "display MISO"},
        {settings.displayCsPin, "display CS"},
        {settings.displayDcPin, "display DC"},
        {settings.displayResetPin, "display reset"},
        {settings.displayBacklightPin, "display backlight"},
        {settings.i2cSdaPin, "I2C SDA"},
        {settings.i2cSclPin, "I2C SCL"},
        {settings.touchInterruptPin, "touch interrupt"},
        {settings.touchResetPin, "touch reset"},
        {settings.navigationUpPin, "navigation up"},
        {settings.navigationDownPin, "navigation down"},
        {settings.navigationLeftPin, "navigation left"},
        {settings.navigationRightPin, "navigation right"},
        {settings.navigationConfirmPin, "navigation confirm"}
    };
    for (const NamedPin &assignment : assignments) {
        if (!addUnique(
                assignment.pin,
                assignment.name,
                pins,
                names,
                count,
                error,
                errorCapacity
            )) return false;
    }
    return true;
}

bool CoreHardwareSettings_load(CoreHardwareSettings &out) {
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(preferences, NAMESPACE, true)) {
        return false;
    }
    const bool primary = readKey(preferences, PRIMARY_KEY, out);
    const bool backup = !primary && readKey(preferences, BACKUP_KEY, out);
    preferences.end();
    if (primary) StorageHealth_noteRead();
    if (backup) StorageHealth_noteRecovery();
    return primary || backup;
}

bool CoreHardwareSettings_save(const CoreHardwareSettings &settings) {
    if (!CoreHardwareSettings_validate(settings, nullptr, 0)) return false;
    StoredSettings stored = {};
    stored.magic = MAGIC;
    stored.version = VERSION;
    stored.payload = settings;
#if defined(__GNUC__)
    __builtin_clear_padding(&stored.payload);
#endif
    stored.checksum = checksum(stored.payload);

    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(preferences, NAMESPACE, false)) {
        StorageHealth_noteWriteFailure();
        return false;
    }
    StoredSettings previous = {};
    const bool previousValid =
        preferences.getBytesLength(PRIMARY_KEY) == sizeof(previous) &&
        preferences.getBytes(PRIMARY_KEY, &previous, sizeof(previous)) ==
            sizeof(previous) && validStored(previous);
    const StoredSettings &recovery = previousValid ? previous : stored;
    bool okay = preferences.putBytes(
        BACKUP_KEY, &recovery, sizeof(recovery)) == sizeof(recovery);
    okay = okay && preferences.putBytes(
        PRIMARY_KEY, &stored, sizeof(stored)) == sizeof(stored);
    StoredSettings verify = {};
    okay = okay && preferences.getBytes(
        PRIMARY_KEY, &verify, sizeof(verify)) == sizeof(verify) &&
        validStored(verify) &&
        memcmp(&verify.payload, &stored.payload, sizeof(stored.payload)) == 0;
    preferences.end();
    if (!okay) {
        StorageHealth_noteWriteFailure();
        return false;
    }
    StorageHealth_noteWrite();
    // GPIO changes take effect after reboot.
    return true;
}

bool CoreHardwareSettings_begin() {
    if (activeReady) return true;
    if (CoreHardwareSettings_load(active)) {
        activeReady = true;
        return true;
    }
    active = CoreHardwareSettings_defaults();
    activeReady = true;
    return CoreHardwareSettings_save(active);
}

const CoreHardwareSettings &CoreHardwareSettings_current() {
    if (!activeReady) CoreHardwareSettings_begin();
    return active;
}

bool CoreHardwareSettings_clear() {
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(preferences, NAMESPACE, false)) {
        return false;
    }
    bool okay = true;
    if (preferences.isKey(PRIMARY_KEY)) {
        okay = preferences.remove(PRIMARY_KEY) && okay;
    }
    if (preferences.isKey(BACKUP_KEY)) {
        okay = preferences.remove(BACKUP_KEY) && okay;
    }
    preferences.end();
    active = CoreHardwareSettings_defaults();
    activeReady = true;
    return okay;
}
