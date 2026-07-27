#include "RadioControlSettingsStore.h"

#include <Preferences.h>
#include <string.h>

#include "Config.h"
#include "Debug.h"
#include "LegacyModelStorage.h"
#include "RadioInputMap.h"
#include "StorageHealth.h"

namespace {

constexpr uint32_t CONTROL_MAGIC = 0x53545843UL;  // 'STXC'
constexpr uint8_t CONTROL_STORAGE_VERSION = 4;
const char *NVS_NAMESPACE = "rctx";
const char *NVS_KEY = "radioMapV3";
const char *NVS_BACKUP_KEY = "radioMapB";

struct StoredRadioControls {
    uint32_t magic;
    uint8_t version;
    RadioControlSettings payload;
    uint32_t checksum;
};

struct StoredRadioControlsV3 {
    uint32_t magic;
    uint8_t version;
    RadioControlSettingsV3 payload;
    uint32_t checksum;
};

static_assert(
    sizeof(StoredRadioControlsV3) == sizeof(StoredRadioControls),
    "Radio input v3 migration expects the former tail padding"
);

// v0.58 and older global radio-control payload. Kept only for one-time NVS
// migration; models are not rewritten and CRSF source numeric values remain
// compatible.
struct RadioControlSettingsV1 {
    bool inputAxesSwapped;
    StickCalibration calibration;
    uint8_t steeringDeadZonePercent;
    uint8_t throttleDeadZonePercent;
};

struct StoredRadioControlsV1 {
    uint32_t magic;
    uint8_t version;
    RadioControlSettingsV1 payload;
    uint32_t checksum;
};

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

void setAxis(
    RadioInputSlotSettings &slot,
    int minimum,
    int center,
    int maximum,
    uint8_t deadZone
) {
    slot.minimum = minimum;
    slot.center = center;
    slot.maximum = maximum;
    slot.deadZonePercent = deadZone;
}

RadioControlSettings migrateV1(const RadioControlSettingsV1 &old) {
    RadioControlSettings settings = RadioControlSettingsStore_defaults();

    // The old "swapped" flag meant the physical wheel and trigger GPIOs had
    // been exchanged. Preserve that physical result by assigning roles to the
    // correct AUX slots, not by carrying a permanent special-case flag.
    settings.inputs[0].gpio = old.inputAxesSwapped ? PIN_THROTTLE : PIN_STEERING;
    settings.inputs[1].gpio = old.inputAxesSwapped ? PIN_STEERING : PIN_THROTTLE;

    setAxis(
        settings.inputs[0],
        old.calibration.steering_min,
        old.calibration.steering_center,
        old.calibration.steering_max,
        old.steeringDeadZonePercent
    );
    setAxis(
        settings.inputs[1],
        old.calibration.throttle_min,
        old.calibration.throttle_center,
        old.calibration.throttle_max,
        old.throttleDeadZonePercent
    );
    RadioControlSettingsStore_sanitize(settings);
    return settings;
}

RadioControlSettings migrateV3(const RadioControlSettingsV3 &old) {
    RadioControlSettings settings = RadioControlSettingsStore_defaults();
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        settings.inputs[slot].gpio = old.inputs[slot].gpio;
        settings.inputs[slot].function = old.inputs[slot].function;
        settings.inputs[slot].minimum = old.inputs[slot].minimum;
        settings.inputs[slot].center = old.inputs[slot].center;
        settings.inputs[slot].maximum = old.inputs[slot].maximum;
        settings.inputs[slot].deadZonePercent =
            old.inputs[slot].deadZonePercent;
        settings.inputs[slot].calibratedInverted = false;
    }
    RadioControlSettingsStore_sanitize(settings);
    return settings;
}

}  // namespace

RadioControlSettings RadioControlSettingsStore_defaults() {
    RadioControlSettings settings = {};
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        settings.inputs[slot].gpio = -1;
        settings.inputs[slot].function = RADIO_INPUT_DISABLED;
        settings.inputs[slot].minimum = 0;
        settings.inputs[slot].center = ADC_MAX_VALUE / 2;
        settings.inputs[slot].maximum = ADC_MAX_VALUE;
        settings.inputs[slot].deadZonePercent = 2;
        settings.inputs[slot].calibratedInverted = false;
    }
    return settings;
}

void RadioControlSettingsStore_sanitize(RadioControlSettings &settings) {
    const RadioControlSettings defaults = RadioControlSettingsStore_defaults();
    bool steeringFound = false;
    bool throttleFound = false;

    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        RadioInputSlotSettings &input = settings.inputs[slot];
        if (!RadioInputMap_isSupportedGpio(input.gpio)) input.gpio = -1;
        if ((int)input.function < (int)RADIO_INPUT_DISABLED ||
            (int)input.function > (int)RADIO_INPUT_BUTTON) {
            input.function = RADIO_INPUT_DISABLED;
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
        }
    }

    // One GPIO cannot safely be sampled as two independently configured
    // controls. Keep the first assignment and disable later duplicates.
    for (uint8_t slot = 0; slot < RADIO_INPUT_SLOT_COUNT; slot++) {
        if (settings.inputs[slot].gpio < 0 ||
            settings.inputs[slot].gpio == RADIO_INPUT_GPIO_TOUCH) continue;
        for (uint8_t later = slot + 1; later < RADIO_INPUT_SLOT_COUNT; later++) {
            if (settings.inputs[later].gpio == settings.inputs[slot].gpio &&
                settings.inputs[later].gpio != RADIO_INPUT_GPIO_TOUCH) {
                settings.inputs[later].gpio = -1;
                settings.inputs[later].function = RADIO_INPUT_DISABLED;
            }
        }
    }
}

bool RadioControlSettingsStore_load(RadioControlSettings &out) {
    Preferences preferences;
    if (!preferences.begin(NVS_NAMESPACE, true)) return false;

    const size_t storedSize = preferences.getBytesLength(NVS_KEY);
    bool loaded = false;
    bool migrated = false;

    if (storedSize == sizeof(StoredRadioControls)) {
        StoredRadioControls stored = {};
        const bool read =
            preferences.getBytes(NVS_KEY, &stored, sizeof(stored)) ==
                sizeof(stored);
        loaded = read && validStored(stored);
        if (loaded) {
            out = stored.payload;
        } else if (read && stored.magic == CONTROL_MAGIC &&
            stored.version == 3) {
            StoredRadioControlsV3 legacy = {};
            memcpy(&legacy, &stored, sizeof(legacy));
            loaded = legacy.checksum == checksum(legacy.payload);
            if (loaded) {
                out = migrateV3(legacy.payload);
                migrated = true;
            }
        }
    } else if (storedSize == sizeof(StoredRadioControlsV1)) {
        StoredRadioControlsV1 stored = {};
        loaded =
            preferences.getBytes(NVS_KEY, &stored, sizeof(stored)) == sizeof(stored) &&
            stored.magic == CONTROL_MAGIC && stored.version == 1 &&
            stored.checksum == checksum(stored.payload);
        if (loaded) {
            out = migrateV1(stored.payload);
            migrated = true;
        }
    }

    if (!loaded && preferences.getBytesLength(NVS_BACKUP_KEY) ==
        sizeof(StoredRadioControls)) {
        StoredRadioControls backup = {};
        const bool backupRead = preferences.getBytes(
            NVS_BACKUP_KEY,
            &backup,
            sizeof(backup)
        ) == sizeof(backup);
        loaded = backupRead && validStored(backup);
        if (loaded) {
            out = backup.payload;
            StorageHealth_noteRecovery();
            DEBUG_PRINTLN("[MODEL] Recovered radio input map from backup");
        } else if (backupRead && backup.magic == CONTROL_MAGIC &&
            backup.version == 3) {
            StoredRadioControlsV3 legacy = {};
            memcpy(&legacy, &backup, sizeof(legacy));
            loaded = legacy.checksum == checksum(legacy.payload);
            if (loaded) {
                out = migrateV3(legacy.payload);
                migrated = true;
                StorageHealth_noteRecovery();
                DEBUG_PRINTLN(
                    "[MODEL] Recovered legacy radio input map from backup"
                );
            }
        }
    }
    preferences.end();

    if (!loaded) {
        if (storedSize != 0) StorageHealth_noteValidationFailure();
        return false;
    }
    StorageHealth_noteRead();
    RadioControlSettingsStore_sanitize(out);
    if (migrated) {
        RadioControlSettingsStore_save(out);
        DEBUG_PRINTF(
            "[MODEL] Migrated legacy radio input map -> v%u\n",
            CONTROL_STORAGE_VERSION
        );
    }
    return true;
}

bool RadioControlSettingsStore_save(const RadioControlSettings &settings) {
    StoredRadioControls stored = {};
    stored.magic = CONTROL_MAGIC;
    stored.version = CONTROL_STORAGE_VERSION;
    stored.payload = settings;
    RadioControlSettingsStore_sanitize(stored.payload);
    stored.checksum = checksum(stored.payload);

    Preferences preferences;
    if (!preferences.begin(NVS_NAMESPACE, false)) {
        DEBUG_PRINTLN("[MODEL] Radio inputs NVS open failed");
        StorageHealth_noteWriteFailure();
        return false;
    }

    StoredRadioControls previous = {};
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
    StoredRadioControls verify = {};
    ok = ok && preferences.getBytes(NVS_KEY, &verify, sizeof(verify)) ==
        sizeof(verify) && validStored(verify);
    preferences.end();
    if (ok) StorageHealth_noteWrite();
    else StorageHealth_noteWriteFailure();
    return ok;
}
