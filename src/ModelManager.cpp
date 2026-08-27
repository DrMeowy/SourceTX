// Model and transmitter-settings storage. NVS access stays on core 1.

#include "ModelManager.h"

#include <Preferences.h>
#include <string.h>

#include "ReceiverProfileBindingStore.h"
#include "ReceiverFailsafeVerificationStore.h"
#include <type_traits>

#include "Config.h"
#include "Debug.h"
#include "DashboardLayoutStore.h"
#include "RadioControlSettingsStore.h"
#include "SharedState.h"
#include "InputManager.h"
#include "ModelDefaults.h"
#include "ModelValidation.h"
#include "RadioInputMap.h"
#include "StorageHealth.h"
#include "SourceTxStorage.h"
#include "TelemetryAlarmPolicy.h"
#include "GpsLapTimer.h"
#include "ModelDeleteTransaction.h"
#include "TouchControlManager.h"
#include "RuntimeSafety.h"
#include "StartupPreflight.h"
#include "ModelSignalProcessor.h"

static const char *NVS_NAMESPACE = "rctx";

static const char *NVS_KEY_ACTIVE_INDEX = "activeIdx";
static const char *NVS_KEY_TX_SETTINGS  = "txSettings";
static const char *NVS_KEY_UI_ACCENT    = "uiAccent";
static const char *NVS_KEY_MODEL_CATALOG = "modelCatalog";
static const char *NVS_KEY_METADATA_SYNC = "modelMetaTxn";
static const char *NVS_KEY_DELETE_JOURNAL = "modelDelTxn";
static const char *NVS_KEY_DELETE_SEQUENCE = "modelDelSeq";
static constexpr uint8_t DELETE_JOURNAL_VERSION = 1;
static bool activeModelStorageHealthy = true;
static bool catalogTransactionHealthy = true;
static bool radioControlStorageHealthy = true;
static RadioControlSettings radioControlSettings;
static bool radioControlSettingsReady = false;

// Fixed scratch storage avoids large loop-task stack frames.
static ModelConfig controlPreviousModelScratch;
static ModelConfig controlNormalizedModelScratch;
static ModelConfig saveNormalizedModelScratch;
static ModelConfig saveActiveModelScratch;
static ModelConfig activeCommitCandidateScratch;
static ModelConfig activeCommitLivePreviousScratch;
static ModelConfig activeCommitStoredPreviousScratch;
static RadioControlSettings radioSaveSanitizedScratch;
static RadioControlSettings radioSavePreviousScratch;
static RadioControlSettings controlNextInputsScratch;
static RadioControlSettings controlPreviousInputsScratch;

static bool normalizeModel(ModelConfig &model);

static void buildModelKey(uint8_t index, char *out, size_t outSize) {
    snprintf(out, outSize, "model%u", (unsigned)(index - 1));
}

static void buildModelMetadataKey(uint8_t index, char *out, size_t outSize) {
    snprintf(out, outSize, "modelMeta%u", (unsigned)(index - 1));
}

static void buildBackupKey(const char *key, char *out, size_t outSize) {
    snprintf(out, outSize, "%sB", key);
}

// Avoid Preferences logging for missing keys.
static size_t storedBytesLength(Preferences &prefs, const char *key) {
    return prefs.isKey(key) ? prefs.getBytesLength(key) : 0;
}

static bool removeModelStorageSlot(uint8_t index) {
    char key[16];
    char backupKey[17];
    char metadataKey[16];
    char metadataBackupKey[17];
    buildModelKey(index, key, sizeof(key));
    buildBackupKey(key, backupKey, sizeof(backupKey));
    buildModelMetadataKey(index, metadataKey, sizeof(metadataKey));
    buildBackupKey(
        metadataKey,
        metadataBackupKey,
        sizeof(metadataBackupKey)
    );

    Preferences prefs;
    if (!SourceTxStorage_openModelPreferences(
            prefs, NVS_NAMESPACE, /*readOnly=*/false
        )) return false;
    bool ok = true;
    if (prefs.isKey(key)) ok = prefs.remove(key) && ok;
    if (prefs.isKey(backupKey)) ok = prefs.remove(backupKey) && ok;
    if (prefs.isKey(metadataKey)) ok = prefs.remove(metadataKey) && ok;
    if (prefs.isKey(metadataBackupKey)) {
        ok = prefs.remove(metadataBackupKey) && ok;
    }
    prefs.end();
    return ok;
}

#define STORAGE_MAGIC 0x52435458UL // RCTX

template <typename Payload>
struct StorageBlob {
    uint32_t magic;
    uint8_t version;
    Payload payload;
    uint32_t checksum;
};

// Compact identity used by Model Select.
struct ModelMetadataRecord {
    char name[sizeof(ModelConfig::name)] = {0};
    char vehicleDescription[sizeof(ModelConfig::vehicleDescription)] = {0};
    uint8_t imageId = MODEL_IMAGE_BUGGY;
};

struct ModelMetadataSyncJournal {
    uint8_t modelIndex = 0;
};

static_assert(
    std::is_trivially_copyable<ModelConfig>::value,
    "ModelConfig NVS payload must remain trivially copyable"
);
static_assert(
    std::is_trivially_copyable<TransmitterSettings>::value,
    "TransmitterSettings NVS payload must remain trivially copyable"
);
static_assert(
    std::is_trivially_copyable<ModelMetadataRecord>::value,
    "Model metadata payload must remain trivially copyable"
);

static uint32_t computeChecksum(const uint8_t *data, size_t len) {
    uint32_t sum = 0;
    for (size_t i = 0; i < len; i++) {
        sum = (sum * 31) + data[i];
    }
    return sum;
}

template <typename Payload>
static uint32_t computePayloadChecksum(const StorageBlob<Payload> &blob) {
    return computeChecksum(reinterpret_cast<const uint8_t *>(&blob.payload),
                            sizeof(Payload));
}

template <typename Payload>
static bool writeBlob(
    Preferences &prefs,
    const char *key,
    const Payload &payload,
    uint8_t storageVersion
) {
    // Static buffers avoid large loop-task stack frames.
    static StorageBlob<Payload> blob;
    static StorageBlob<Payload> previous;
    static StorageBlob<Payload> verify;
    memset(&blob, 0, sizeof(blob));
    memset(&previous, 0, sizeof(previous));
    memset(&verify, 0, sizeof(verify));
    blob.magic = STORAGE_MAGIC;
    blob.version = storageVersion;
    blob.payload = payload;
#if defined(__GNUC__)
    __builtin_clear_padding(&blob.payload);
#endif
    blob.checksum = computePayloadChecksum(blob);

    const bool previousEnvelopeValid =
        storedBytesLength(prefs, key) == sizeof(previous) &&
        prefs.getBytes(key, &previous, sizeof(previous)) == sizeof(previous) &&
        previous.magic == STORAGE_MAGIC &&
        previous.checksum == computePayloadChecksum(previous);
    const bool previousCurrent =
        previousEnvelopeValid && previous.version == storageVersion;

    // Skip identical writes.
    if (
        previousCurrent &&
        memcmp(&previous.payload, &payload, sizeof(Payload)) == 0
    ) {
        return true;
    }

    // Backups must match the current schema.
    const StorageBlob<Payload> &recovery = previousCurrent
        ? previous
        : blob;
    char backupKey[17];
    buildBackupKey(key, backupKey, sizeof(backupKey));
    if (prefs.putBytes(backupKey, &recovery, sizeof(recovery)) !=
        sizeof(recovery)) {
        StorageHealth_noteWriteFailure();
        return false;
    }

    size_t written = prefs.putBytes(key, &blob, sizeof(blob));

    if (written != sizeof(blob)) {
        DEBUG_PRINTF("[MODEL] writeBlob failed for key '%s' (wrote %u of %u bytes)\n",
                     key, (unsigned)written, (unsigned)sizeof(blob));
        StorageHealth_noteWriteFailure();
        return false;
    }

    const bool verified =
        prefs.getBytes(key, &verify, sizeof(verify)) == sizeof(verify) &&
        verify.magic == STORAGE_MAGIC &&
        verify.version == storageVersion &&
        verify.checksum == computePayloadChecksum(verify);
    if (!verified) {
        DEBUG_PRINTF("[MODEL] write verification failed for key '%s'\n", key);
        StorageHealth_noteWriteFailure();
        return false;
    }

    StorageHealth_noteWrite();
    return true;
}

// Validates an NVS envelope without modifying outPayload on failure.
template <typename Payload>
static bool readBlobAtKey(
    Preferences &prefs,
    const char *key,
    Payload &outPayload,
    uint8_t expectedVersion
) {
    // See writeBlob(): model envelopes are too large for repeated nested
    // stack allocation on the UI task.
    static StorageBlob<Payload> blob;

    size_t expectedSize = sizeof(blob);
    size_t storedSize = storedBytesLength(prefs, key);

    if (storedSize != expectedSize) {
        // Missing key returns 0 here; a size mismatch means either nothing was ever saved, or a firmware/struct
        // layout change happened without a version bump. Either way, don't trust it.
        return false;
    }

    size_t readSize = prefs.getBytes(key, &blob, expectedSize);

    if (readSize != expectedSize) {
        DEBUG_PRINTF("[MODEL] readBlob short read for key '%s'\n", key);
        return false;
    }

    if (blob.magic != STORAGE_MAGIC) {
        DEBUG_PRINTF("[MODEL] readBlob bad magic for key '%s'\n", key);
        return false;
    }

    if (blob.version != expectedVersion) {
        DEBUG_PRINTF("[MODEL] readBlob version mismatch for key '%s' (got %u, want %u)\n",
                     key, blob.version, expectedVersion);
        return false;
    }

    uint32_t expectedChecksum = computePayloadChecksum(blob);
    if (blob.checksum != expectedChecksum) {
        DEBUG_PRINTF("[MODEL] readBlob checksum mismatch for key '%s'\n", key);
        return false;
    }

    outPayload = blob.payload;
    return true;
}

template <typename Payload>
static bool readBlob(
    Preferences &prefs,
    const char *key,
    Payload &outPayload,
    uint8_t expectedVersion,
    bool recordFailure = true
) {
    if (readBlobAtKey(prefs, key, outPayload, expectedVersion)) {
        StorageHealth_noteRead();
        return true;
    }

    char backupKey[17];
    buildBackupKey(key, backupKey, sizeof(backupKey));
    if (readBlobAtKey(prefs, backupKey, outPayload, expectedVersion)) {
        StorageHealth_noteRecovery();
        StorageHealth_noteRead();
        DEBUG_PRINTF("[MODEL] Recovered key '%s' from backup\n", key);
        return true;
    }

    if (
        recordFailure &&
        (storedBytesLength(prefs, key) != 0 ||
         storedBytesLength(prefs, backupKey) != 0)
    ) {
        StorageHealth_noteValidationFailure();
    }
    return false;
}

static bool readModelBlob(
    Preferences &prefs,
    const char *key,
    ModelConfig &out,
    bool &normalized
) {
    normalized = false;
    if (!readBlobAtKey(
            prefs,
            key,
            out,
            MODEL_MANAGER_STORAGE_VERSION
        )) return false;

    const ModelValidationResult validation = ModelValidation_normalize(out);
    normalized = validation == MODEL_VALIDATION_NORMALIZED;
    return validation != MODEL_VALIDATION_INVALID;
}

static bool readModelBlobWithBackup(
    Preferences &prefs,
    const char *key,
    uint8_t index,
    ModelConfig &out,
    bool &normalized
) {
    if (readModelBlob(prefs, key, out, normalized)) {
        StorageHealth_noteRead();
        return true;
    }

    char backupKey[17];
    buildBackupKey(key, backupKey, sizeof(backupKey));
    if (readModelBlob(prefs, backupKey, out, normalized)) {
        StorageHealth_noteRecovery();
        StorageHealth_noteRead();
        DEBUG_PRINTF("[MODEL] Recovered slot %u from backup\n", index);
        return true;
    }
    if (storedBytesLength(prefs, key) != 0 ||
        storedBytesLength(prefs, backupKey) != 0) {
        StorageHealth_noteValidationFailure();
    }
    return false;
}

static constexpr uint8_t MODEL_METADATA_SYNC_VERSION = 1;

static ModelMetadataRecord metadataFromModel(const ModelConfig &model) {
    ModelMetadataRecord metadata;
    strncpy(metadata.name, model.name, sizeof(metadata.name) - 1);
    metadata.name[sizeof(metadata.name) - 1] = '\0';
    strncpy(
        metadata.vehicleDescription,
        model.vehicleDescription,
        sizeof(metadata.vehicleDescription) - 1
    );
    metadata.vehicleDescription[sizeof(metadata.vehicleDescription) - 1] =
        '\0';
    metadata.imageId = model.imageId < MODEL_IMAGE_COUNT
        ? (uint8_t)model.imageId
        : (uint8_t)MODEL_IMAGE_BUGGY;
    return metadata;
}

static ModelMetadataRecord defaultMetadata(uint8_t index) {
    ModelMetadataRecord metadata;
    snprintf(metadata.name, sizeof(metadata.name), "MODEL %02u", index);
    snprintf(
        metadata.vehicleDescription,
        sizeof(metadata.vehicleDescription),
        "NO DESCRIPTION"
    );
    metadata.imageId = MODEL_IMAGE_BUGGY;
    return metadata;
}

static bool metadataValid(const ModelMetadataRecord &metadata) {
    return memchr(metadata.name, '\0', sizeof(metadata.name)) != nullptr &&
        memchr(
            metadata.vehicleDescription,
            '\0',
            sizeof(metadata.vehicleDescription)
        ) != nullptr &&
        metadata.imageId < MODEL_IMAGE_COUNT;
}

static bool readModelMetadataAtKey(
    Preferences &prefs,
    const char *key,
    ModelMetadataRecord &out
) {
    ModelMetadataRecord candidate;
    if (!readBlobAtKey(
            prefs,
            key,
            candidate,
            MODEL_METADATA_STORAGE_VERSION
        ) || !metadataValid(candidate)) {
        return false;
    }
    out = candidate;
    return true;
}

static bool readModelMetadata(
    Preferences &prefs,
    uint8_t index,
    ModelMetadataRecord &out,
    bool *outPrimaryValid = nullptr
) {
    char key[16];
    char backupKey[17];
    buildModelMetadataKey(index, key, sizeof(key));
    buildBackupKey(key, backupKey, sizeof(backupKey));
    if (readModelMetadataAtKey(prefs, key, out)) {
        if (outPrimaryValid != nullptr) *outPrimaryValid = true;
        StorageHealth_noteRead();
        return true;
    }
    if (readModelMetadataAtKey(prefs, backupKey, out)) {
        if (outPrimaryValid != nullptr) *outPrimaryValid = false;
        StorageHealth_noteRecovery();
        StorageHealth_noteRead();
        DEBUG_PRINTF("[MODEL] Recovered metadata %u from backup\n", index);
        return true;
    }
    return false;
}

static bool writeModelMetadata(
    Preferences &prefs,
    uint8_t index,
    const ModelMetadataRecord &metadata
) {
    char key[16];
    buildModelMetadataKey(index, key, sizeof(key));
    return writeBlob(
        prefs,
        key,
        metadata,
        MODEL_METADATA_STORAGE_VERSION
    );
}

static bool clearMetadataSyncJournal(Preferences &prefs) {
    char backupKey[17];
    buildBackupKey(
        NVS_KEY_METADATA_SYNC,
        backupKey,
        sizeof(backupKey)
    );
    bool ok = true;
    if (prefs.isKey(NVS_KEY_METADATA_SYNC)) {
        ok = prefs.remove(NVS_KEY_METADATA_SYNC) && ok;
    }
    if (prefs.isKey(backupKey)) ok = prefs.remove(backupKey) && ok;
    return ok;
}

static bool repairModelMetadata(
    Preferences &prefs,
    uint8_t index,
    ModelMetadataRecord *outMetadata = nullptr
) {
    char modelKey[16];
    buildModelKey(index, modelKey, sizeof(modelKey));
    ModelConfig &model = saveActiveModelScratch;
    bool normalized = false;
    const bool loaded = readModelBlobWithBackup(
        prefs,
        modelKey,
        index,
        model,
        normalized
    );
    const ModelMetadataRecord metadata = loaded
        ? metadataFromModel(model)
        : defaultMetadata(index);
    if (!writeModelMetadata(prefs, index, metadata)) return false;
    if (outMetadata != nullptr) *outMetadata = metadata;
    return true;
}

static bool recoverMetadataSyncJournal(Preferences &prefs) {
    char backupKey[17];
    buildBackupKey(
        NVS_KEY_METADATA_SYNC,
        backupKey,
        sizeof(backupKey)
    );
    const bool present = prefs.isKey(NVS_KEY_METADATA_SYNC) ||
        prefs.isKey(backupKey);
    if (!present) return true;

    ModelMetadataSyncJournal journal;
    const bool journalValid = readBlob(
        prefs,
        NVS_KEY_METADATA_SYNC,
        journal,
        MODEL_METADATA_SYNC_VERSION,
        false
    ) && journal.modelIndex >= 1 &&
        journal.modelIndex <= MODEL_COUNT_MAX;

    bool repaired = true;
    if (journalValid) {
        repaired = repairModelMetadata(prefs, journal.modelIndex);
    } else {
        // A damaged marker cannot identify the interrupted slot. Rebuild only compact metadata for the current
        // collection; full model records are never rewritten by this recovery path.
        uint8_t count = 1;
        if (!readBlob(
                prefs,
                NVS_KEY_MODEL_CATALOG,
                count,
                MODEL_CATALOG_STORAGE_VERSION,
                false
            ) || count < 1 || count > MODEL_COUNT_MAX) {
            count = 1;
        }
        for (uint8_t index = 1; index <= count; index++) {
            repaired = repairModelMetadata(prefs, index) && repaired;
        }
    }

    if (!repaired || !clearMetadataSyncJournal(prefs)) return false;
    StorageHealth_noteRecovery();
    DEBUG_PRINTLN("[MODEL] Recovered interrupted model metadata sync");
    return true;
}

static uint8_t clampModelIndex(uint8_t index) {
    if (index < 1) return 1;
    if (index > MODEL_COUNT_MAX) return MODEL_COUNT_MAX;
    return index;
}

static void ensureRadioControlSettings() {
    if (radioControlSettingsReady) return;

    if (!RadioControlSettingsStore_load(radioControlSettings)) {
        radioControlSettings = RadioControlSettingsStore_defaults();
        radioControlStorageHealthy =
            RadioControlSettingsStore_save(radioControlSettings);
        DEBUG_PRINTLN("[MODEL] Created empty global radio control profile");
    } else {
        radioControlStorageHealthy = true;
    }

    radioControlSettingsReady = true;
    SharedState_setRadioControlSettings(radioControlSettings);
    InputManager_configureRadioInputs(radioControlSettings);
}

static bool sanitizeTransmitterSettings(TransmitterSettings &settings) {
    const TransmitterSettings before = settings;
    settings.activeModelIndex = clampModelIndex(settings.activeModelIndex);
    if (
        settings.batteryType < BATTERY_TYPE_1S ||
        settings.batteryType > BATTERY_TYPE_AUTO
    ) {
        settings.batteryType = BATTERY_TYPE_AUTO;
    }

    // Reject invalid threshold combinations and restore defaults rather
    // than interpreting malformed data as a request to disable alarms.
    if (
        settings.batteryLowMvPerCell <
            SourceTxDefaults::BATTERY_LOW_MIN_MV_PER_CELL ||
        settings.batteryLowMvPerCell >
            SourceTxDefaults::BATTERY_LOW_MAX_MV_PER_CELL ||
        settings.batteryCriticalMvPerCell <
            SourceTxDefaults::BATTERY_CRITICAL_MIN_MV_PER_CELL ||
        settings.batteryCriticalMvPerCell >
            SourceTxDefaults::BATTERY_CRITICAL_MAX_MV_PER_CELL ||
        settings.batteryCriticalMvPerCell >= settings.batteryLowMvPerCell
    ) {
        settings.batteryWarningsEnabled = true;
        settings.batteryLowMvPerCell =
            SourceTxDefaults::TX_BATTERY_LOW_MV_PER_CELL;
        settings.batteryCriticalMvPerCell =
            SourceTxDefaults::TX_BATTERY_CRITICAL_MV_PER_CELL;
    }
    // Keep persisted display settings inside the supported runtime range.
    if (
        settings.displayBrightnessPercent < 20 ||
        settings.displayBrightnessPercent > 100
    ) {
        settings.displayBrightnessPercent =
            SourceTxDefaults::DISPLAY_BRIGHTNESS_PERCENT;
        settings.displayTimeoutMinutes =
            SourceTxDefaults::DISPLAY_TIMEOUT_MINUTES;
    } else if (
        settings.displayTimeoutMinutes != 0 &&
        settings.displayTimeoutMinutes != 1 &&
        settings.displayTimeoutMinutes != 2 &&
        settings.displayTimeoutMinutes != 5 &&
        settings.displayTimeoutMinutes != 10
    ) {
        settings.displayTimeoutMinutes =
            SourceTxDefaults::DISPLAY_TIMEOUT_MINUTES;
    }

    if (settings.unitSystem > UNIT_SYSTEM_IMPERIAL) {
        settings.unitSystem = UNIT_SYSTEM_METRIC;
    }
    if (
        settings.bootSplashSeconds < 2 ||
        settings.bootSplashSeconds > 4
    ) {
        settings.bootSplashSeconds = SourceTxDefaults::BOOT_SPLASH_SECONDS;
    }
    if (
        settings.themeMode != UI_THEME_DARK &&
        settings.themeMode != UI_THEME_LIGHT
    ) {
        settings.themeMode = UI_THEME_DARK;
    }
    if (
        settings.inactivityAlarmMinutes != 0 &&
        settings.inactivityAlarmMinutes != 5 &&
        settings.inactivityAlarmMinutes != 10 &&
        settings.inactivityAlarmMinutes != 15 &&
        settings.inactivityAlarmMinutes != 30
    ) {
        settings.inactivityAlarmMinutes =
            SourceTxDefaults::INACTIVITY_ALARM_MINUTES;
    }
    if (settings.soundVolumePercent > 100) {
        settings.soundVolumePercent =
            SourceTxDefaults::FEEDBACK_LEVEL_PERCENT;
    }
    if (settings.vibrationStrengthPercent > 100) {
        settings.vibrationStrengthPercent =
            SourceTxDefaults::FEEDBACK_LEVEL_PERCENT;
    }
    if (settings.switchAFunction > SWITCH_FUNCTION_DRIVE_PROFILE) {
        settings.switchAFunction = SWITCH_FUNCTION_NONE;
    }
    if (settings.switchBFunction > SWITCH_FUNCTION_DRIVE_PROFILE) {
        settings.switchBFunction = SWITCH_FUNCTION_NONE;
    }
    const uint8_t sanitizedLqWarning =
        TelemetryAlarmPolicy::sanitizeWarningPercent(
            settings.telemetryLqWarningPercent);
    if (settings.telemetryLqWarningPercent != sanitizedLqWarning) {
        settings.telemetryLqWarningPercent = sanitizedLqWarning;
    }
    const uint16_t sanitizedLossDelay =
        TelemetryAlarmPolicy::sanitizeLossDelayMs(
            settings.telemetryLossDelayMs);
    if (settings.telemetryLossDelayMs != sanitizedLossDelay) {
        settings.telemetryLossDelayMs = sanitizedLossDelay;
    }
    TelemetryThresholdSettings &thresholds = settings.telemetryThresholds;
    thresholds.maximumTemperatureC = (int16_t)constrain(
        (int)thresholds.maximumTemperatureC, -20, 200);
    thresholds.maximumCurrentDeciA = (uint16_t)constrain(
        (int)thresholds.maximumCurrentDeciA, 1, 2000);
    thresholds.maximumCapacityMah = (uint16_t)constrain(
        (int)thresholds.maximumCapacityMah, 100, 60000);
    thresholds.maximumRpmHundreds = (uint16_t)constrain(
        (int)thresholds.maximumRpmHundreds, 1, 1000);
    thresholds.maximumSpeedDeciKph = (uint16_t)constrain(
        (int)thresholds.maximumSpeedDeciKph, 10, 5000);
    // Automatic receiver/model matching is an experimental opt-in. Any current-generation record stores a
    // normal boolean, while a rejected or newly-created record always defaults to disabled.
    settings.experimentalAutoModelMatch =
        settings.experimentalAutoModelMatch ? true : false;
    return memcmp(&before, &settings, sizeof(settings)) != 0;
}

static void applyDefaultSurfaceInputRoutes(ModelConfig &model) {
    // Physical control ownership and calibration belong to the transmitter, but output routing belongs to each
    // model.
    const int8_t steeringSlot = RadioInputMap_findFunction(
        radioControlSettings,
        RADIO_INPUT_STEERING
    );
    const int8_t throttleSlot = RadioInputMap_findFunction(
        radioControlSettings,
        RADIO_INPUT_THROTTLE
    );
    if (steeringSlot >= 0) {
        model.channels[0].source =
            RadioInputMap_slotToSource((uint8_t)steeringSlot);
    }
    if (throttleSlot >= 0) {
        model.channels[1].source =
            RadioInputMap_slotToSource((uint8_t)throttleSlot);
    }
}

ModelConfig ModelManager_createDefaultModel(uint8_t index) {
    ModelConfig model = ModelDefaults::model();

    index = clampModelIndex(index);

    snprintf(model.name, sizeof(model.name), "MODEL %02d", index);

    if (radioControlSettingsReady) {
        ModelManager_applyRadioControlSettings(model);
        applyDefaultSurfaceInputRoutes(model);
    }

    return model;
}

TransmitterSettings ModelManager_createDefaultTransmitterSettings() {
    return ModelDefaults::transmitter();
}

RadioControlSettings ModelManager_getRadioControlSettings() {
    if (!radioControlSettingsReady) {
        ensureRadioControlSettings();
    }
    return radioControlSettings;
}

bool ModelManager_previewRadioControlSettings(
    const RadioControlSettings &settings
) {
    RadioControlSettings sanitized = settings;
    RadioControlSettingsStore_sanitize(sanitized);
    bool published = SharedState_setRadioControlSettings(
        sanitized, pdMS_TO_TICKS(2));
    if (!published) {
        published = SharedState_setRadioControlSettings(
            sanitized, pdMS_TO_TICKS(10));
    }
    if (!published) return false;
    radioControlSettings = sanitized;
    radioControlSettingsReady = true;
    return true;
}

bool ModelManager_saveRadioControlSettings(
    const RadioControlSettings &settings
) {
    ensureRadioControlSettings();
    RadioControlSettings &sanitized = radioSaveSanitizedScratch;
    sanitized = settings;
    RadioControlSettingsStore_sanitize(sanitized);
    RadioControlSettings &previous = radioSavePreviousScratch;
    previous = radioControlSettings;
    const bool inheritedConfigurationInhibit =
        RuntimeSafety_snapshot().configurationInhibit;
    RuntimeSafety_setConfigurationInhibit(true);
    if (!RadioControlSettingsStore_save(sanitized)) {
        radioControlStorageHealthy = false;
        StartupPreflight_requireRecheck();
        RuntimeSafety_setFaultInhibit(true);
        if (!inheritedConfigurationInhibit) {
            RuntimeSafety_setConfigurationInhibit(false);
        }
        return false;
    }
    radioControlStorageHealthy = true;
    radioControlSettings = sanitized;
    radioControlSettingsReady = true;
    uint32_t publishedGeneration = 0;
    bool published = SharedState_setRadioControlSettings(
        radioControlSettings,
        pdMS_TO_TICKS(10),
        &publishedGeneration
    );
    if (!published) {
        published = SharedState_setRadioControlSettings(
            radioControlSettings,
            pdMS_TO_TICKS(50),
            &publishedGeneration
        );
    }
    if (published) {
        published = SharedState_waitForControlConfigurationApplied(
            publishedGeneration,
            pdMS_TO_TICKS(50)
        );
    }
    if (!published) {
        DEBUG_PRINTLN("[MODEL] Radio controls saved but live publish failed");
        const bool restored = RadioControlSettingsStore_save(previous);
        radioControlSettings = previous;
        radioControlStorageHealthy = restored;
        uint32_t restoredGeneration = 0;
        const bool restoredLive = SharedState_setRadioControlSettings(
            previous,
            pdMS_TO_TICKS(50),
            &restoredGeneration
        ) && SharedState_waitForControlConfigurationApplied(
            restoredGeneration,
            pdMS_TO_TICKS(50)
        );
        InputManager_configureRadioInputs(previous);
        StartupPreflight_requireRecheck();
        if (!restored || !restoredLive) RuntimeSafety_setFaultInhibit(true);
        if (!inheritedConfigurationInhibit) {
            RuntimeSafety_setConfigurationInhibit(false);
        }
        return false;
    }
    InputManager_configureRadioInputs(radioControlSettings);
    ModelSignalProcessor_requestDynamicReset();
    StartupPreflight_requireRecheck();
    if (!inheritedConfigurationInhibit) {
        RuntimeSafety_setConfigurationInhibit(false);
    }
    DEBUG_PRINTLN("[MODEL] Saved global radio control profile");
    return true;
}

bool ModelManager_commitControlConfiguration(
    uint8_t modelIndex,
    const ModelConfig &model,
    const RadioControlSettings &settings
) {
    modelIndex = clampModelIndex(modelIndex);
    ensureRadioControlSettings();

    RadioControlSettings &nextInputs = controlNextInputsScratch;
    nextInputs = settings;
    RadioControlSettingsStore_sanitize(nextInputs);
    RadioControlSettings &previousInputs = controlPreviousInputsScratch;
    previousInputs = radioControlSettings;

    ModelConfig &previousModel = controlPreviousModelScratch;
    uint8_t activeIndex = modelIndex;
    // This transaction only updates the active slot. Inactive edits use
    // saveModelToStorage(); activation uses its own confirmation and preflight.
    if (!SharedState_getActiveModel(previousModel, activeIndex) ||
        activeIndex != modelIndex) return false;

    const bool inheritedConfigurationInhibit =
        RuntimeSafety_snapshot().configurationInhibit;
    RuntimeSafety_setConfigurationInhibit(true);

    if (!RadioControlSettingsStore_save(nextInputs)) {
        radioControlStorageHealthy = false;
        StartupPreflight_requireRecheck();
        RuntimeSafety_setFaultInhibit(true);
        if (!inheritedConfigurationInhibit) {
            RuntimeSafety_setConfigurationInhibit(false);
        }
        return false;
    }

    // Normalize the candidate model against the candidate global input map.
    radioControlSettings = nextInputs;
    radioControlSettingsReady = true;
    if (!ModelManager_saveModelToStorage(modelIndex, model)) {
        // Roll the model back under the matching previous input map; model
        // normalization mirrors calibration/dead-zone fields from that map.
        radioControlSettings = previousInputs;
        const bool restoredModel =
            ModelManager_saveModelToStorage(modelIndex, previousModel);
        const bool restoredInputs =
            RadioControlSettingsStore_save(previousInputs);
        radioControlSettings = previousInputs;
        radioControlStorageHealthy = restoredInputs;
        StartupPreflight_requireRecheck();
        if (!restoredModel || !restoredInputs) {
            RuntimeSafety_setFaultInhibit(true);
            return false;
        }
        if (!inheritedConfigurationInhibit) {
            RuntimeSafety_setConfigurationInhibit(false);
        }
        return false;
    }

    ModelConfig &normalized = controlNormalizedModelScratch;
    normalized = model;
    if (!normalizeModel(normalized)) {
        radioControlSettings = previousInputs;
        const bool restoredModel =
            ModelManager_saveModelToStorage(modelIndex, previousModel);
        const bool restoredInputs =
            RadioControlSettingsStore_save(previousInputs);
        radioControlSettings = previousInputs;
        radioControlStorageHealthy = restoredInputs;
        StartupPreflight_requireRecheck();
        if (!restoredModel || !restoredInputs) {
            RuntimeSafety_setFaultInhibit(true);
            return false;
        }
        if (!inheritedConfigurationInhibit) {
            RuntimeSafety_setConfigurationInhibit(false);
        }
        return false;
    }

    uint32_t publishedGeneration = 0;
    const bool livePublished = SharedState_setControlConfiguration(
            normalized,
            modelIndex,
            nextInputs,
            pdMS_TO_TICKS(10),
            &publishedGeneration
        ) && SharedState_waitForControlConfigurationApplied(
            publishedGeneration,
            pdMS_TO_TICKS(50)
        );
    if (!livePublished) {
        radioControlSettings = previousInputs;
        const bool restoredModel =
            ModelManager_saveModelToStorage(modelIndex, previousModel);
        const bool restoredInputs =
            RadioControlSettingsStore_save(previousInputs);
        radioControlSettings = previousInputs;
        radioControlStorageHealthy = restoredInputs;
        uint32_t restoredGeneration = 0;
        const bool restoredLive = SharedState_setControlConfiguration(
            previousModel,
            modelIndex,
            previousInputs,
            pdMS_TO_TICKS(50),
            &restoredGeneration
        ) && SharedState_waitForControlConfigurationApplied(
            restoredGeneration,
            pdMS_TO_TICKS(50)
        );
        InputManager_configureRadioInputs(previousInputs);
        StartupPreflight_requireRecheck();
        if (!restoredModel || !restoredInputs || !restoredLive) {
            RuntimeSafety_setFaultInhibit(true);
            return false;
        }
        if (!inheritedConfigurationInhibit) {
            RuntimeSafety_setConfigurationInhibit(false);
        }
        return false;
    }

    radioControlStorageHealthy = true;
    InputManager_configureRadioInputs(nextInputs);
    ModelSignalProcessor_requestDynamicReset();
    StartupPreflight_requireRecheck();
    if (!inheritedConfigurationInhibit) {
        RuntimeSafety_setConfigurationInhibit(false);
    }
    DEBUG_PRINTLN("[MODEL] Control configuration committed atomically");
    return true;
}

void ModelManager_applyRadioControlSettings(ModelConfig &model) {
    if (!radioControlSettingsReady) ensureRadioControlSettings();
    model.inputAxesSwapped = false;
    const int8_t steeringSlot = RadioInputMap_findFunction(
        radioControlSettings,
        RADIO_INPUT_STEERING
    );
    const int8_t throttleSlot = RadioInputMap_findFunction(
        radioControlSettings,
        RADIO_INPUT_THROTTLE
    );
    if (steeringSlot >= 0) {
        const RadioInputSlotSettings &input =
            radioControlSettings.inputs[steeringSlot];
        model.calibration.steering_min = input.minimum;
        model.calibration.steering_center = input.center;
        model.calibration.steering_max = input.maximum;
        model.steeringDeadZonePercent = input.deadZonePercent;
    }
    if (throttleSlot >= 0) {
        const RadioInputSlotSettings &input =
            radioControlSettings.inputs[throttleSlot];
        model.calibration.throttle_min = input.minimum;
        model.calibration.throttle_center = input.center;
        model.calibration.throttle_max = input.maximum;
        model.throttleDeadZonePercent = input.deadZonePercent;
    }
}

bool ModelManager_loadModelFromStorage(
    uint8_t index,
    ModelConfig &out,
    bool *outFallbackPersisted
) {
    index = clampModelIndex(index);
    if (outFallbackPersisted != nullptr) *outFallbackPersisted = false;

    char key[16];
    buildModelKey(index, key, sizeof(key));

    Preferences prefs;
    if (!SourceTxStorage_openModelPreferences(
            prefs, NVS_NAMESPACE, /*readOnly=*/true
        )) {
        DEBUG_PRINTLN("[MODEL] Preferences.begin (read) failed, using default");
        out = ModelManager_createDefaultModel(index);
        return false;
    }

    ModelConfig loaded;
    bool normalized = false;
    bool ok = readModelBlobWithBackup(prefs, key, index, loaded, normalized);
    prefs.end();

    if (!ok) {
        DEBUG_PRINTF("[MODEL] Slot %u missing/corrupt, using default\n", index);
        out = ModelManager_createDefaultModel(index);
        ensureRadioControlSettings();
        ModelManager_applyRadioControlSettings(out);

        const bool fallbackPersisted =
            ModelManager_saveModelToStorage(index, out);
        if (outFallbackPersisted != nullptr) {
            *outFallbackPersisted = fallbackPersisted;
        }
        return false;
    }

    out = loaded;
    ensureRadioControlSettings();
    ModelManager_applyRadioControlSettings(out);
    if (normalized) {
        DEBUG_PRINTF(
            "[MODEL] Normalized slot %u for storage v%u\n",
            index,
            MODEL_MANAGER_STORAGE_VERSION
        );
        ModelManager_saveModelToStorage(index, out);
    }
    return true;
}

bool ModelManager_loadModelCatalog(ModelCatalog &outCatalog) {
    ModelCatalog_clear(outCatalog);
    const uint8_t modelCount = ModelManager_getModelCount();

    Preferences prefs;
    if (!SourceTxStorage_openModelPreferences(
            prefs, NVS_NAMESPACE, /*readOnly=*/false
        )) {
        for (uint8_t index = 1; index <= modelCount; index++) {
            const ModelMetadataRecord metadata = defaultMetadata(index);
            ModelCatalog_setIdentity(
                outCatalog,
                index,
                metadata.name,
                metadata.vehicleDescription,
                (ModelImageId)metadata.imageId
            );
        }
        DEBUG_PRINTLN("[MODEL] Compact catalog used RAM defaults; NVS unavailable");
        return false;
    }

    bool allMetadataHealthy = recoverMetadataSyncJournal(prefs);
    for (uint8_t index = 1; index <= modelCount; index++) {
        ModelMetadataRecord metadata;
        bool primaryValid = false;
        if (!readModelMetadata(prefs, index, metadata, &primaryValid)) {
            // This is the one-time migration path from the old count-only catalog, and the recovery path for an
            // individually damaged metadata record. Only this slot's full model is inspected.
            if (!repairModelMetadata(prefs, index, &metadata)) {
                metadata = defaultMetadata(index);
                allMetadataHealthy = false;
            }
        } else if (!primaryValid) {
            // A valid backup keeps the menu usable, but immediately restore
            // the primary so the next fault still has redundant recovery.
            allMetadataHealthy =
                writeModelMetadata(prefs, index, metadata) &&
                allMetadataHealthy;
        }
        ModelCatalog_setIdentity(
            outCatalog,
            index,
            metadata.name,
            metadata.vehicleDescription,
            (ModelImageId)metadata.imageId
        );
    }
    prefs.end();
    return allMetadataHealthy;
}

bool ModelManager_saveModelToStorage(uint8_t index, const ModelConfig &model) {
    index = clampModelIndex(index);
    ModelConfig &normalized = saveNormalizedModelScratch;
    normalized = model;
    if (!normalizeModel(normalized)) {
        DEBUG_PRINTF("[MODEL] Rejected unsafe model %u\n", index);
        return false;
    }

    // Identify active-slot failures even when NVS cannot be opened.
    ModelConfig &active = saveActiveModelScratch;
    uint8_t activeIndex = 1;
    const bool activeKnown = SharedState_getActiveModel(
        active,
        activeIndex,
        pdMS_TO_TICKS(10)
    );

    char key[16];
    buildModelKey(index, key, sizeof(key));

    Preferences prefs;
    if (!SourceTxStorage_openModelPreferences(
            prefs, NVS_NAMESPACE, /*readOnly=*/false
        )) {
        DEBUG_PRINTLN("[MODEL] Preferences.begin (write) failed");
        if (!activeKnown || activeIndex == index) {
            activeModelStorageHealthy = false;
            StartupPreflight_requireRecheck();
            RuntimeSafety_setFaultInhibit(true);
        }
        return false;
    }

    bool syncReady = recoverMetadataSyncJournal(prefs);
    const ModelMetadataRecord desiredMetadata = metadataFromModel(normalized);
    ModelMetadataRecord storedMetadata;
    bool metadataPrimaryValid = false;
    const bool metadataChanged =
        !readModelMetadata(
            prefs,
            index,
            storedMetadata,
            &metadataPrimaryValid
        ) ||
        !metadataPrimaryValid ||
        memcmp(
            &storedMetadata,
            &desiredMetadata,
            sizeof(desiredMetadata)
        ) != 0;

    ModelMetadataSyncJournal metadataJournal;
    metadataJournal.modelIndex = index;
    const bool journaled = syncReady && (
        !metadataChanged || writeBlob(
            prefs,
            NVS_KEY_METADATA_SYNC,
            metadataJournal,
            MODEL_METADATA_SYNC_VERSION
        )
    );
    const bool modelSaved = journaled &&
        writeBlob(prefs, key, normalized, MODEL_STORAGE_VERSION);
    const bool metadataSaved = modelSaved && (
        !metadataChanged ||
        writeModelMetadata(prefs, index, desiredMetadata)
    );
    const bool journalCleared = metadataSaved && (
        !metadataChanged || clearMetadataSyncJournal(prefs)
    );
    const bool ok = syncReady && modelSaved && metadataSaved && journalCleared;
    prefs.end();

    if (ok) {
        DEBUG_PRINTF("[MODEL] Saved model %u: %s\n", index, normalized.name);
    } else {
        DEBUG_PRINTF("[MODEL] Failed to save model %u\n", index);
    }

    if (activeKnown &&
        activeIndex == index) {
        activeModelStorageHealthy = ok && catalogTransactionHealthy &&
            !SourceTxStorage_recoveryRequired();
        if (!activeModelStorageHealthy) {
            StartupPreflight_requireRecheck();
            RuntimeSafety_setFaultInhibit(true);
        }
    } else if (!activeKnown && !ok) {
        // Unknown write targets keep output locked until the active model is verified.
        activeModelStorageHealthy = false;
        StartupPreflight_requireRecheck();
        RuntimeSafety_setFaultInhibit(true);
    }

    return ok;
}

static bool normalizeModel(ModelConfig &model) {
    ensureRadioControlSettings();
    ModelManager_applyRadioControlSettings(model);
    return ModelValidation_normalize(model) != MODEL_VALIDATION_INVALID;
}

bool ModelManager_previewActiveModel(uint8_t modelIndex, ModelConfig &model) {
    modelIndex = clampModelIndex(modelIndex);
    ModelConfig &candidate = activeCommitCandidateScratch;
    candidate = model;
    if (!normalizeModel(candidate)) return false;

    ModelConfig &previous = activeCommitLivePreviousScratch;
    uint8_t liveIndex = modelIndex;
    if (!SharedState_getActiveModel(previous, liveIndex) ||
        liveIndex != modelIndex) return false;

    uint32_t generation = 0;
    if (!SharedState_setActiveModel(
            candidate,
            modelIndex,
            pdMS_TO_TICKS(10),
            &generation
        ) || !SharedState_waitForControlConfigurationApplied(
            generation,
            pdMS_TO_TICKS(50)
        )) return false;

    model = candidate;
    ModelSignalProcessor_requestDynamicReset();
    return true;
}

bool ModelManager_commitActiveModel(
    uint8_t modelIndex,
    ModelConfig &model,
    ActiveModelCommitPolicy policy
) {
    modelIndex = clampModelIndex(modelIndex);
    ModelConfig &candidate = activeCommitCandidateScratch;
    candidate = model;
    if (!normalizeModel(candidate)) return false;

    ModelConfig &previousLive = activeCommitLivePreviousScratch;
    uint8_t liveIndex = modelIndex;
    if (!SharedState_getActiveModel(previousLive, liveIndex) ||
        liveIndex != modelIndex) return false;

    ModelConfig &previousStored = activeCommitStoredPreviousScratch;
    bool fallbackPersisted = false;
    if (!ModelManager_loadModelFromStorage(
            modelIndex,
            previousStored,
            &fallbackPersisted
        ) && !fallbackPersisted) return false;

    const bool requirePreflight =
        policy == ACTIVE_MODEL_COMMIT_REQUIRE_PREFLIGHT;
    const bool inheritedConfigurationInhibit =
        RuntimeSafety_snapshot().configurationInhibit;
    if (requirePreflight) RuntimeSafety_setConfigurationInhibit(true);

    if (!ModelManager_saveModelToStorage(modelIndex, candidate)) {
        if (requirePreflight) {
            StartupPreflight_requireRecheck();
            if (!inheritedConfigurationInhibit) {
                RuntimeSafety_setConfigurationInhibit(false);
            }
        }
        return false;
    }

    uint32_t generation = 0;
    const bool published = SharedState_setActiveModel(
            candidate,
            modelIndex,
            pdMS_TO_TICKS(10),
            &generation
        ) && SharedState_waitForControlConfigurationApplied(
            generation,
            pdMS_TO_TICKS(50)
        );
    if (!published) {
        const bool restoredStorage =
            ModelManager_saveModelToStorage(modelIndex, previousStored);
        uint32_t restoredGeneration = 0;
        const bool restoredLive = SharedState_setActiveModel(
                previousStored,
                modelIndex,
                pdMS_TO_TICKS(50),
                &restoredGeneration
            ) && SharedState_waitForControlConfigurationApplied(
                restoredGeneration,
                pdMS_TO_TICKS(50)
            );
        ModelSignalProcessor_requestDynamicReset();
        if (requirePreflight) StartupPreflight_requireRecheck();
        if (!restoredStorage || !restoredLive) {
            RuntimeSafety_setFaultInhibit(true);
            return false;
        }
        if (requirePreflight && !inheritedConfigurationInhibit) {
            RuntimeSafety_setConfigurationInhibit(false);
        }
        return false;
    }

    model = candidate;
    ModelSignalProcessor_requestDynamicReset();
    if (requirePreflight) {
        RuntimeSafety_configureThrottleHold(
            candidate.throttleHold.enabled,
            candidate.throttleHold.holdPercent
        );
        RuntimeSafety_setThrottleHoldActive(false);
        StartupPreflight_requireRecheck();
        if (!inheritedConfigurationInhibit) {
            RuntimeSafety_setConfigurationInhibit(false);
        }
    }
    return true;
}

bool ModelManager_setActiveModelIndex(uint8_t index) {
    index = clampModelIndex(index);

    Preferences prefs;
    if (!SourceTxStorage_openModelPreferences(
            prefs, NVS_NAMESPACE, /*readOnly=*/false
        )) {
        DEBUG_PRINTLN("[MODEL] Preferences.begin (write) failed for active index");
        return false;
    }

    bool ok = writeBlob(
        prefs,
        NVS_KEY_ACTIVE_INDEX,
        index,
        ACTIVE_INDEX_STORAGE_VERSION
    );
    prefs.end();

    return ok;
}

uint8_t ModelManager_getPersistedActiveModelIndex() {
    Preferences prefs;
    if (!SourceTxStorage_openModelPreferences(
            prefs, NVS_NAMESPACE, /*readOnly=*/true
        )) {
        return 1;
    }

    uint8_t index = 1;
    bool ok = readBlob(
        prefs,
        NVS_KEY_ACTIVE_INDEX,
        index,
        ACTIVE_INDEX_STORAGE_VERSION
    );
    prefs.end();

    if (!ok) {
        return 1;
    }

    return clampModelIndex(index);
}

uint8_t ModelManager_getModelCount() {
    Preferences prefs;
    if (!SourceTxStorage_openModelPreferences(
            prefs, NVS_NAMESPACE, /*readOnly=*/false
        )) return 1;

    uint8_t count = 1;
    const bool loaded = readBlob(
        prefs,
        NVS_KEY_MODEL_CATALOG,
        count,
        MODEL_CATALOG_STORAGE_VERSION,
        false
    );
    if (loaded && count >= 1 && count <= MODEL_COUNT_MAX) {
        prefs.end();
        return count;
    }

    count = 1;
    const bool saved = writeBlob(
        prefs,
        NVS_KEY_MODEL_CATALOG,
        count,
        MODEL_CATALOG_STORAGE_VERSION
    );
    prefs.end();
    DEBUG_PRINTF(
        "[MODEL] Created model catalog with %u model%s\n",
        count,
        saved ? "" : " (RAM fallback)"
    );
    return count;
}

bool ModelManager_saveModelCount(uint8_t count) {
    if (count < 1 || count > MODEL_COUNT_MAX) {
        catalogTransactionHealthy = false;
        return false;
    }
    Preferences prefs;
    if (!SourceTxStorage_openModelPreferences(
            prefs, NVS_NAMESPACE, /*readOnly=*/false
        )) {
        catalogTransactionHealthy = false;
        return false;
    }
    const bool ok = writeBlob(
        prefs,
        NVS_KEY_MODEL_CATALOG,
        count,
        MODEL_CATALOG_STORAGE_VERSION
    );
    prefs.end();
    catalogTransactionHealthy = ok;
    return ok;
}

static bool loadDeleteJournal(
    ModelDeleteJournal &journal,
    bool &present
) {
    present = false;
    Preferences prefs;
    if (!SourceTxStorage_openModelPreferences(
            prefs, NVS_NAMESPACE, /*readOnly=*/false)) return false;
    char backupKey[17];
    buildBackupKey(
        NVS_KEY_DELETE_JOURNAL,
        backupKey,
        sizeof(backupKey)
    );
    present = prefs.isKey(NVS_KEY_DELETE_JOURNAL) ||
        prefs.isKey(backupKey);
    const bool loaded = !present || readBlob(
        prefs,
        NVS_KEY_DELETE_JOURNAL,
        journal,
        DELETE_JOURNAL_VERSION
    );
    prefs.end();
    return loaded && (!present || ModelDeleteTransaction_valid(journal));
}

static bool saveDeleteJournal(const ModelDeleteJournal &journal) {
    if (!ModelDeleteTransaction_valid(journal)) return false;
    Preferences prefs;
    if (!SourceTxStorage_openModelPreferences(
            prefs, NVS_NAMESPACE, /*readOnly=*/false)) return false;
    const bool ok = writeBlob(
        prefs,
        NVS_KEY_DELETE_JOURNAL,
        journal,
        DELETE_JOURNAL_VERSION
    );
    prefs.end();
    return ok;
}

static bool clearDeleteJournal() {
    Preferences prefs;
    if (!SourceTxStorage_openModelPreferences(
            prefs, NVS_NAMESPACE, /*readOnly=*/false)) return false;
    char backupKey[17];
    buildBackupKey(
        NVS_KEY_DELETE_JOURNAL,
        backupKey,
        sizeof(backupKey)
    );
    bool ok = true;
    if (prefs.isKey(NVS_KEY_DELETE_JOURNAL)) {
        ok = prefs.remove(NVS_KEY_DELETE_JOURNAL) && ok;
    }
    if (prefs.isKey(backupKey)) ok = prefs.remove(backupKey) && ok;
    ok = ok && !prefs.isKey(NVS_KEY_DELETE_JOURNAL) &&
        !prefs.isKey(backupKey);
    prefs.end();
    return ok;
}

static bool nextDeleteTransactionId(uint32_t &out) {
    Preferences prefs;
    if (!SourceTxStorage_openModelPreferences(
            prefs, NVS_NAMESPACE, /*readOnly=*/false)) return false;
    uint32_t next = prefs.getUInt(NVS_KEY_DELETE_SEQUENCE, 0) + 1U;
    if (next == 0) next = 1;
    const bool ok = prefs.putUInt(NVS_KEY_DELETE_SEQUENCE, next) ==
        sizeof(next) && prefs.getUInt(NVS_KEY_DELETE_SEQUENCE, 0) == next;
    prefs.end();
    if (ok) out = next;
    return ok;
}

static bool moveModelForDeletion(uint8_t source, uint8_t destination) {
    ModelConfig shifted;
    if (!ModelManager_loadModelFromStorage(source, shifted)) return false;

    char sourceDefault[sizeof(shifted.name)];
    snprintf(sourceDefault, sizeof(sourceDefault), "MODEL %02u", source);
    if (strncmp(shifted.name, sourceDefault, sizeof(shifted.name)) == 0) {
        snprintf(
            shifted.name,
            sizeof(shifted.name),
            "MODEL %02u",
            destination
        );
    }
    return ModelManager_saveModelToStorage(destination, shifted);
}

static bool resumeDeleteTransaction(
    ModelDeleteJournal &journal,
    uint8_t &outActiveIndex
) {
    for (uint8_t step = 0; step < 64; step++) {
        const ModelDeleteAction action =
            ModelDeleteTransaction_next(journal);
        bool ok = false;
        switch (action.kind) {
            case MODEL_DELETE_ACTION_MOVE_MODEL:
                ok = moveModelForDeletion(
                    action.sourceIndex,
                    action.destinationIndex
                );
                break;
            case MODEL_DELETE_ACTION_SAVE_ACTIVE:
                ok = ModelManager_setActiveModelIndex(
                    journal.correctedActiveIndex
                );
                break;
            case MODEL_DELETE_ACTION_UPDATE_BINDINGS:
                ok = ReceiverProfileBindingStore_applyModelDeletion(
                    journal.deletedIndex,
                    journal.transactionId
                ) && ReceiverFailsafeVerificationStore_clear();
                break;
            case MODEL_DELETE_ACTION_UPDATE_GPS:
                ok = GpsLapTimer_applyModelDeletion(
                    journal.deletedIndex,
                    journal.previousCount,
                    journal.transactionId
                );
                break;
            case MODEL_DELETE_ACTION_UPDATE_TOUCH:
                ok = TouchControlManager_applyModelDeletion(
                    journal.deletedIndex,
                    journal.previousCount,
                    journal.transactionId
                );
                break;
            case MODEL_DELETE_ACTION_SAVE_CATALOG:
                ok = ModelManager_saveModelCount(
                    journal.previousCount - 1
                );
                break;
            case MODEL_DELETE_ACTION_REMOVE_TAIL:
                ok = removeModelStorageSlot(journal.previousCount);
                break;
            case MODEL_DELETE_ACTION_COMPLETE:
                outActiveIndex = journal.correctedActiveIndex;
                return clearDeleteJournal();
            default:
                return false;
        }
        if (!ok) return false;
        if (!ModelDeleteTransaction_complete(journal, action) ||
            !saveDeleteJournal(journal)) return false;
    }
    return false;
}

static bool recoverPendingDeleteTransaction() {
    ModelDeleteJournal journal;
    bool present = false;
    if (!loadDeleteJournal(journal, present)) return false;
    if (!present) return true;

    uint8_t active = 1;
    DEBUG_PRINTF(
        "[MODEL] Resuming deletion transaction %lu at phase %u\n",
        (unsigned long)journal.transactionId,
        (unsigned)journal.phase
    );
    return resumeDeleteTransaction(journal, active);
}

bool ModelManager_appendDefaultModel(
    uint8_t &outIndex,
    ModelConfig &outModel
) {
    const uint8_t count = ModelManager_getModelCount();
    if (count >= MODEL_COUNT_MAX) return false;

    const uint8_t newIndex = count + 1;
    ModelConfig candidate = ModelManager_createDefaultModel(newIndex);
    if (!ModelManager_saveModelToStorage(newIndex, candidate)) return false;
    if (!ModelManager_saveModelCount(newIndex)) {
        removeModelStorageSlot(newIndex);
        return false;
    }

    outIndex = newIndex;
    outModel = candidate;
    GpsLapTimer_onModelCreated(newIndex);
    DEBUG_PRINTF("[MODEL] Added model %u\n", newIndex);
    return true;
}

bool ModelManager_saveImportedModelToStorage(
    uint8_t index,
    const ModelConfig &model
) {
    const uint8_t count = ModelManager_getModelCount();
    if (index < 1 || index > count + 1 || index > MODEL_COUNT_MAX) {
        return false;
    }
    if (!ModelManager_saveModelToStorage(index, model)) return false;
    if (index <= count) return true;
    if (ModelManager_saveModelCount(index)) return true;
    removeModelStorageSlot(index);
    return false;
}

bool ModelManager_truncateModelCollection(uint8_t count) {
    uint8_t current = ModelManager_getModelCount();
    const uint8_t active = ModelManager_getPersistedActiveModelIndex();
    if (count < active || count < 1 || count > current) return false;
    while (current > count) {
        uint8_t correctedActive = active;
        if (!ModelManager_deleteModel(current, correctedActive)) return false;
        current = ModelManager_getModelCount();
    }
    return true;
}

bool ModelManager_deleteModel(
    uint8_t index,
    uint8_t &outActiveIndex
) {
    if (!recoverPendingDeleteTransaction()) {
        catalogTransactionHealthy = false;
        activeModelStorageHealthy = false;
        return false;
    }
    const uint8_t count = ModelManager_getModelCount();
    if (count <= 1 || index < 1 || index > count) return false;

    uint8_t active = ModelManager_getPersistedActiveModelIndex();
    const uint8_t newCount = count - 1;
    if (active > index) active--;
    else if (active == index) active = index <= newCount ? index : newCount;

    uint32_t transactionId = 0;
    if (!nextDeleteTransactionId(transactionId)) return false;
    ModelDeleteJournal journal;
    journal.transactionId = transactionId;
    journal.deletedIndex = index;
    journal.previousCount = count;
    journal.nextModelDestination = index;
    journal.correctedActiveIndex = active;
    journal.phase = MODEL_DELETE_MOVE_MODELS;
    if (!saveDeleteJournal(journal) ||
        !resumeDeleteTransaction(journal, outActiveIndex)) {
        catalogTransactionHealthy = false;
        activeModelStorageHealthy = false;
        DEBUG_PRINTF(
            "[MODEL] Deletion transaction %lu paused for recovery\n",
            (unsigned long)transactionId
        );
        return false;
    }
    catalogTransactionHealthy = true;
    DEBUG_PRINTF("[MODEL] Deleted model %u, %u remain\n", index, newCount);
    return true;
}

bool ModelManager_copyModel(uint8_t srcIndex, uint8_t dstIndex) {
    srcIndex = clampModelIndex(srcIndex);
    dstIndex = clampModelIndex(dstIndex);

    if (srcIndex == dstIndex) {
        DEBUG_PRINTLN("[MODEL] Copy skipped, source == destination");
        return false;
    }

    ModelConfig source;
    ModelManager_loadModelFromStorage(srcIndex, source);

    bool ok = ModelManager_saveModelToStorage(dstIndex, source);

    if (ok) {
        GpsLapTimer_onModelCopied(srcIndex, dstIndex);
        DEBUG_PRINTF("[MODEL] Copied model %u -> %u\n", srcIndex, dstIndex);
    }

    return ok;
}

bool ModelManager_resetModel(uint8_t index) {
    index = clampModelIndex(index);

    ModelConfig defaultModel = ModelManager_createDefaultModel(index);
    bool ok = ModelManager_saveModelToStorage(index, defaultModel);

    if (ok) {
        ReceiverFailsafeVerificationStore_invalidate(index);
        GpsLapTimer_onModelReset(index);
        DEBUG_PRINTF("[MODEL] Reset model %u to default\n", index);
    }

    return ok;
}

bool ModelManager_renameModel(uint8_t index, const char *newName) {
    index = clampModelIndex(index);

    if (newName == nullptr) {
        DEBUG_PRINTLN("[MODEL] Rename failed, newName is null");
        return false;
    }

    ModelConfig model;
    ModelManager_loadModelFromStorage(index, model);

    strncpy(model.name, newName, sizeof(model.name) - 1);
    model.name[sizeof(model.name) - 1] = '\0';

    bool ok = ModelManager_saveModelToStorage(index, model);

    if (ok) {
        DEBUG_PRINTF("[MODEL] Renamed model %u to '%s'\n", index, model.name);
    }

    return ok;
}

bool ModelManager_loadTransmitterSettings(TransmitterSettings &out) {
    Preferences prefs;
    if (!SourceTxStorage_openModelPreferences(
            prefs, NVS_NAMESPACE, /*readOnly=*/true
        )) {
        DEBUG_PRINTLN(
            "[MODEL] Preferences.begin (read) failed for tx settings, "
            "using default"
        );
        out = ModelManager_createDefaultTransmitterSettings();
        return false;
    }

    TransmitterSettings loaded;
    const bool ok = readBlob(
        prefs,
        NVS_KEY_TX_SETTINGS,
        loaded,
        TRANSMITTER_SETTINGS_STORAGE_VERSION
    );
    prefs.end();

    if (!ok) {
        DEBUG_PRINTLN("[MODEL] Tx settings missing/corrupt, using default");
        out = ModelManager_createDefaultTransmitterSettings();
        ModelManager_saveTransmitterSettings(out);
        return false;
    }

    const bool normalized = sanitizeTransmitterSettings(loaded);
    out = loaded;
    if (normalized) ModelManager_saveTransmitterSettings(out);
    return true;
}

bool ModelManager_saveTransmitterSettings(const TransmitterSettings &settings) {
    TransmitterSettings sanitized = settings;
    sanitizeTransmitterSettings(sanitized);
    Preferences prefs;
    if (!SourceTxStorage_openModelPreferences(
            prefs, NVS_NAMESPACE, /*readOnly=*/false
        )) {
        DEBUG_PRINTLN("[MODEL] Preferences.begin (write) failed for tx settings");
        return false;
    }

    bool ok = writeBlob(
        prefs,
        NVS_KEY_TX_SETTINGS,
        sanitized,
        TRANSMITTER_SETTINGS_STORAGE_VERSION
    );
    prefs.end();

    return ok;
}

UiAccentColor ModelManager_loadUiAccentColor() {
    Preferences prefs;
    if (!SourceTxStorage_openModelPreferences(
            prefs, NVS_NAMESPACE, /*readOnly=*/true
        )) {
        return UI_ACCENT_BLUE;
    }
    uint8_t value = prefs.getUChar(NVS_KEY_UI_ACCENT, UI_ACCENT_BLUE);
    prefs.end();
    if (value >= UI_ACCENT_COUNT) value = UI_ACCENT_BLUE;
    return (UiAccentColor)value;
}

bool ModelManager_saveUiAccentColor(UiAccentColor color) {
    if (color >= UI_ACCENT_COUNT) color = UI_ACCENT_BLUE;
    Preferences prefs;
    if (!SourceTxStorage_openModelPreferences(
            prefs, NVS_NAMESPACE, /*readOnly=*/false
        )) return false;
    if (prefs.getUChar(NVS_KEY_UI_ACCENT, 0xFF) == (uint8_t)color) {
        prefs.end();
        return true;
    }
    const size_t written = prefs.putUChar(NVS_KEY_UI_ACCENT, (uint8_t)color);
    prefs.end();
    return written == sizeof(uint8_t);
}

bool ModelManager_factoryReset() {
    DEBUG_PRINTLN("[MODEL] Factory reset requested");

    const bool inheritedConfigurationInhibit =
        RuntimeSafety_snapshot().configurationInhibit;
    RuntimeSafety_setConfigurationInhibit(true);

    // Keep output inhibited until all reset records verify.
    radioControlStorageHealthy = false;
    catalogTransactionHealthy = false;
    activeModelStorageHealthy = false;

    Preferences prefs;
    if (!SourceTxStorage_openModelPreferences(
            prefs, NVS_NAMESPACE, /*readOnly=*/false
        )) {
        DEBUG_PRINTLN("[MODEL] Preferences.begin (write) failed during factory reset");
        StartupPreflight_requireRecheck();
        RuntimeSafety_setFaultInhibit(true);
        if (!inheritedConfigurationInhibit) {
            RuntimeSafety_setConfigurationInhibit(false);
        }
        return false;
    }

    bool clearedOk = prefs.clear();
    prefs.end();

    if (!clearedOk) {
        DEBUG_PRINTLN("[MODEL] Preferences.clear() failed during factory reset");
        StartupPreflight_requireRecheck();
        RuntimeSafety_setFaultInhibit(true);
        if (!inheritedConfigurationInhibit) {
            RuntimeSafety_setConfigurationInhibit(false);
        }
        return false;
    }

    bool allOk = true;

    if (!ReceiverProfileBindingStore_clear()) allOk = false;
    if (!ReceiverFailsafeVerificationStore_clear()) allOk = false;
    if (!DashboardLayoutStore_clearAll()) allOk = false;

    radioControlSettings = RadioControlSettingsStore_defaults();
    radioControlSettingsReady = true;
    const bool radioSaved =
        RadioControlSettingsStore_save(radioControlSettings);
    radioControlStorageHealthy = radioSaved;
    if (!radioSaved) {
        allOk = false;
    }
    SharedState_setRadioControlSettings(radioControlSettings);
    InputManager_configureRadioInputs(radioControlSettings);

    ModelConfig defaultModel = ModelManager_createDefaultModel(1);
    const bool modelSaved = ModelManager_saveModelToStorage(1, defaultModel);
    if (!modelSaved) {
        allOk = false;
    }
    const bool countSaved = ModelManager_saveModelCount(1);
    if (!countSaved) {
        allOk = false;
    }

    const bool activeSaved = ModelManager_setActiveModelIndex(1);
    if (!activeSaved) {
        allOk = false;
    }

    uint32_t resetGeneration = 0;
    const bool livePublished = SharedState_setControlConfiguration(
        defaultModel,
        1,
        radioControlSettings,
        pdMS_TO_TICKS(50),
        &resetGeneration
    ) && SharedState_waitForControlConfigurationApplied(
        resetGeneration,
        pdMS_TO_TICKS(50)
    );
    if (!livePublished) {
        DEBUG_PRINTLN("[MODEL] Factory reset live publication failed");
        allOk = false;
    }

    TransmitterSettings defaultSettings = ModelManager_createDefaultTransmitterSettings();
    if (!ModelManager_saveTransmitterSettings(defaultSettings)) {
        allOk = false;
    }

    catalogTransactionHealthy = countSaved;
    activeModelStorageHealthy =
        modelSaved && countSaved && activeSaved && livePublished && allOk &&
        !SourceTxStorage_recoveryRequired();
    StartupPreflight_requireRecheck();
    if (!allOk || !radioControlStorageHealthy ||
        !activeModelStorageHealthy) {
        RuntimeSafety_setFaultInhibit(true);
    }
    if (allOk && !inheritedConfigurationInhibit) {
        RuntimeSafety_setConfigurationInhibit(false);
    }

    if (allOk) {
        DEBUG_PRINTLN("[MODEL] Factory reset complete");
    } else {
        DEBUG_PRINTLN("[MODEL] Factory reset completed with errors");
    }

    return allOk;
}

void ModelManager_begin() {
    SourceTxStorage_begin();
    catalogTransactionHealthy = recoverPendingDeleteTransaction();
    if (!catalogTransactionHealthy) {
        StorageHealth_noteValidationFailure();
        DEBUG_PRINTLN(
            "[MODEL] Catalog deletion recovery incomplete; outputs remain locked"
        );
    }

    const uint8_t modelCount = ModelManager_getModelCount();
    uint8_t bootIndex = ModelManager_getPersistedActiveModelIndex();
    if (bootIndex > modelCount) bootIndex = 1;

    ModelManager_loadModel(bootIndex);

    DEBUG_PRINTLN("[SYSTEM] ModelManager ready (NVS storage active)");
}

bool ModelManager_loadModel(uint8_t index) {
    index = clampModelIndex(index);
    const uint8_t modelCount = ModelManager_getModelCount();
    if (index > modelCount) index = 1;

    ModelConfig model;
    bool fallbackPersisted = false;
    const bool loaded = ModelManager_loadModelFromStorage(
        index,
        model,
        &fallbackPersisted
    );
    activeModelStorageHealthy =
        catalogTransactionHealthy &&
        !SourceTxStorage_recoveryRequired() &&
        (loaded || fallbackPersisted);

    bool ok = SharedState_setActiveModel(model, index);

    if (ok) {
        DEBUG_PRINTF("[MODEL] Loaded model %u: %s\n", index, model.name);

        // Remember this as the model to auto-load next boot. This is a small, infrequent write (only happens when
        // the user actually switches models), so it is not a flash-wear concern in normal use.
        ModelManager_setActiveModelIndex(index);
    } else {
        DEBUG_PRINTLN("[MODEL] Failed to load model into SharedState");
    }

    return ok;
}

bool ModelManager_isActiveModelStorageHealthy() {
    return activeModelStorageHealthy &&
        catalogTransactionHealthy &&
        radioControlStorageHealthy &&
        !SourceTxStorage_recoveryRequired();
}

bool ModelManager_saveActiveModel() {
    ModelConfig model;
    uint8_t index;

    if (!SharedState_getActiveModel(model, index)) {
        DEBUG_PRINTLN("[MODEL] Save failed, could not read active model from SharedState");
        return false;
    }

    return ModelManager_saveModelToStorage(index, model);
}
