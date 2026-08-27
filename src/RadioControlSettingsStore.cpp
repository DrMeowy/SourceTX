#include "RadioControlSettingsStore.h"

#include <Preferences.h>
#include <string.h>

#include "Config.h"
#include "Debug.h"
#include "RadioInputMap.h"
#include "StorageHealth.h"

namespace {

constexpr uint32_t CONTROL_MAGIC = 0x53545843UL;  // 'STXC'
constexpr uint8_t CONTROL_STORAGE_VERSION = 7;
const char *NVS_NAMESPACE = "rctx";
const char *NVS_KEY = "radioMapV3";
const char *NVS_BACKUP_KEY = "radioMapB";

struct StoredRadioControls {
    uint32_t magic;
    uint8_t version;
    RadioControlSettings payload;
    uint32_t checksum;
};

StoredRadioControls readScratch;
StoredRadioControls saveScratch;
StoredRadioControls previousScratch;
StoredRadioControls verifyScratch;

template <typename T>
uint32_t checksum(const T &settings) {
    const uint8_t *bytes = reinterpret_cast<const uint8_t *>(&settings);
    uint32_t value = 0;
    for (size_t index = 0; index < sizeof(settings); index++) {
        value = value * 31U + bytes[index];
    }
    return value;
}

bool validStored(const StoredRadioControls &stored) {
    return stored.magic == CONTROL_MAGIC &&
        stored.version == CONTROL_STORAGE_VERSION &&
        stored.checksum == checksum(stored.payload);
}

bool validAxis(int minimum, int center, int maximum) {
    return minimum >= 0 && maximum <= ADC_MAX_VALUE &&
        minimum < center && center < maximum;
}

bool readStoredKey(
    Preferences &preferences,
    const char *key,
    RadioControlSettings &out
) {
    if (preferences.getBytesLength(key) != sizeof(StoredRadioControls)) {
        return false;
    }

    StoredRadioControls &stored = readScratch;
    stored = StoredRadioControls{};
    if (
        preferences.getBytes(key, &stored, sizeof(stored)) != sizeof(stored) ||
        !validStored(stored)
    ) {
        return false;
    }

    out = stored.payload;
    return true;
}

}  // namespace

RadioControlSettings RadioControlSettingsStore_defaults() {
    return RadioControlSettings{};
}

void RadioControlSettingsStore_sanitize(RadioControlSettings &settings) {
    const RadioControlSettings defaults = RadioControlSettingsStore_defaults();
    bool steeringFound = false;
    bool throttleFound = false;
    bool holdFound = false;
    bool driveModeFound = false;
    bool absFound = false;
    bool armFound = false;

    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        RadioInputSlotSettings &input = settings.inputs[slot];
        if (!RadioInputMap_isSupportedGpio(input.gpio)) input.gpio = -1;
        if ((int)input.function < (int)RADIO_INPUT_DISABLED ||
            (int)input.function >= (int)RADIO_INPUT_FUNCTION_COUNT) {
            input.function = RADIO_INPUT_DISABLED;
        }
        if (input.gpio == -1) {
            input.secondaryGpio = -1;
            input.function = RADIO_INPUT_DISABLED;
        }
        if (!RadioInputMap_isFunctionSupportedOnGpio(
                input.gpio,
                input.function
            )) {
            input.function = RADIO_INPUT_DISABLED;
        }
        if (!RadioInputMap_usesSecondaryGpio(input.function)) {
            input.secondaryGpio = -1;
        } else if (
            !RadioInputMap_isSupportedGpio(input.secondaryGpio) ||
            input.secondaryGpio == RADIO_INPUT_GPIO_TOUCH ||
            input.secondaryGpio == input.gpio
        ) {
            input.secondaryGpio = -1;
        }
        if (!validAxis(input.minimum, input.center, input.maximum)) {
            input.minimum = defaults.inputs[slot].minimum;
            input.center = defaults.inputs[slot].center;
            input.maximum = defaults.inputs[slot].maximum;
        }
        if (input.deadZonePercent > 20) input.deadZonePercent = 2;
        // Steering and throttle are unique logical roles. If corrupt storage
        // contains duplicates, the first assignment wins deterministically.
        if (input.function == RADIO_INPUT_STEERING) {
            if (steeringFound) input.function = RADIO_INPUT_ANALOG;
            steeringFound = true;
        } else if (input.function == RADIO_INPUT_THROTTLE) {
            if (throttleFound) input.function = RADIO_INPUT_ANALOG;
            throttleFound = true;
        } else if (input.function == RADIO_INPUT_THROTTLE_HOLD_BUTTON) {
            if (holdFound) input.function = RADIO_INPUT_BUTTON;
            holdFound = true;
        } else if (
            input.function == RADIO_INPUT_DRIVE_MODE_BUTTON ||
            input.function == RADIO_INPUT_DRIVE_MODE_3POS_ANALOG ||
            input.function == RADIO_INPUT_DRIVE_MODE_3POS_DIGITAL
        ) {
            if (driveModeFound) {
                input.function = RadioInputMap_isAnalog(input.function)
                    ? RADIO_INPUT_ANALOG
                    : RADIO_INPUT_BUTTON;
                input.secondaryGpio = -1;
            }
            driveModeFound = true;
        } else if (input.function == RADIO_INPUT_BRAKE_ABS_BUTTON) {
            if (absFound) input.function = RADIO_INPUT_BUTTON;
            absFound = true;
        } else if (input.function == RADIO_INPUT_ARM_SWITCH) {
            if (armFound) input.function = RADIO_INPUT_SWITCH_2POS;
            armFound = true;
        }
    }

    // One physical GPIO cannot belong to two controls or to both contacts of
    // different composite switches. Earlier slots win deterministically.
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        RadioInputSlotSettings &input = settings.inputs[slot];
        if (input.gpio >= 0) {
            bool duplicate = false;
            for (uint8_t earlier = 0; earlier < slot; earlier++) {
                const RadioInputSlotSettings &prior = settings.inputs[earlier];
                if (prior.gpio == input.gpio ||
                    prior.secondaryGpio == input.gpio) {
                    duplicate = true;
                    break;
                }
            }
            if (duplicate) input = defaults.inputs[slot];
        }
        if (input.secondaryGpio < 0) continue;
        for (uint8_t earlier = 0; earlier < slot; earlier++) {
            const RadioInputSlotSettings &prior = settings.inputs[earlier];
            if (prior.gpio == input.secondaryGpio ||
                prior.secondaryGpio == input.secondaryGpio) {
                input.secondaryGpio = -1;
                break;
            }
        }
    }
}

bool RadioControlSettingsStore_load(RadioControlSettings &out) {
    Preferences preferences;
    if (!preferences.begin(NVS_NAMESPACE, true)) return false;

    const size_t storedSize = preferences.getBytesLength(NVS_KEY);
    bool loaded = false;
    bool recovered = false;
    loaded = readStoredKey(preferences, NVS_KEY, out);
    if (!loaded) {
        loaded = readStoredKey(
            preferences,
            NVS_BACKUP_KEY,
            out
        );
        recovered = loaded;
        if (recovered) StorageHealth_noteRecovery();
    }
    preferences.end();

    if (!loaded) {
        if (storedSize != 0) StorageHealth_noteValidationFailure();
        return false;
    }
    StorageHealth_noteRead();
    RadioControlSettingsStore_sanitize(out);
    if (recovered) {
        RadioControlSettingsStore_save(out);
        DEBUG_PRINTF("[MODEL] Recovered radio input map v%u\n",
            CONTROL_STORAGE_VERSION);
    }
    return true;
}

bool RadioControlSettingsStore_save(const RadioControlSettings &settings) {
    StoredRadioControls &stored = saveScratch;
    stored = StoredRadioControls{};
    stored.magic = CONTROL_MAGIC;
    stored.version = CONTROL_STORAGE_VERSION;
    stored.payload = settings;
    RadioControlSettingsStore_sanitize(stored.payload);
#if defined(__GNUC__)
    __builtin_clear_padding(&stored.payload);
#endif
    stored.checksum = checksum(stored.payload);

    Preferences preferences;
    if (!preferences.begin(NVS_NAMESPACE, false)) {
        DEBUG_PRINTLN("[MODEL] Radio inputs NVS open failed");
        StorageHealth_noteWriteFailure();
        return false;
    }

    StoredRadioControls &previous = previousScratch;
    previous = StoredRadioControls{};
    const bool previousValid =
        preferences.getBytesLength(NVS_KEY) == sizeof(previous) &&
        preferences.getBytes(NVS_KEY, &previous, sizeof(previous)) ==
            sizeof(previous) &&
        validStored(previous);
    if (
        previousValid &&
        memcmp(&previous.payload, &stored.payload, sizeof(stored.payload)) == 0
    ) {
        preferences.end();
        return true;
    }
    const StoredRadioControls &recovery = previousValid ? previous : stored;
    if (preferences.putBytes(NVS_BACKUP_KEY, &recovery, sizeof(recovery)) !=
        sizeof(recovery)) {
        preferences.end();
        StorageHealth_noteWriteFailure();
        return false;
    }

    bool ok = preferences.putBytes(NVS_KEY, &stored, sizeof(stored)) ==
        sizeof(stored);
    StoredRadioControls &verify = verifyScratch;
    verify = StoredRadioControls{};
    ok = ok && preferences.getBytes(NVS_KEY, &verify, sizeof(verify)) ==
        sizeof(verify) && validStored(verify);
    preferences.end();
    if (ok) StorageHealth_noteWrite();
    else StorageHealth_noteWriteFailure();
    return ok;
}
