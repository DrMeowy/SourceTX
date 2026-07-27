// ==========================================================
// ModelManager.cpp
//
// Brief: Owns all persistent storage. Loads/saves the model
// collection, active model index, and global transmitter
// settings via ESP32 Preferences (NVS). Every stored blob is
// wrapped with a magic number, a version byte, and a checksum;
// anything that fails those checks falls back to a compiled-in
// default rather than producing garbage channel data.
//
// All NVS access here is expected to run on core 1 only
// (setup(), MenuManager). The CRSF task never calls into this
// file; it only reads whatever ModelManager already pushed into
// SharedState.
// ==========================================================

#include "ModelManager.h"

#include <Preferences.h>
#include <string.h>
#include <type_traits>

#include "Config.h"
#include "Debug.h"
#include "RadioControlSettingsStore.h"
#include "SharedState.h"
#include "InputManager.h"
#include "LegacyModelStorage.h"
#include "RadioInputMap.h"
#include "StorageHealth.h"
#include "ThrottleCurveUtils.h"

// ==========================================================
// NVS NAMESPACE / KEYS
//
// Preferences namespaces are limited to 15 chars, and key names
// to 15 chars as well -- both of the strings below fit that.
// One key per model slot ("model0".."model19"), plus one for the
// active index and one for global transmitter settings.
// ==========================================================

static const char *NVS_NAMESPACE = "rctx"; // "RC TX" -- 4 chars, well within limit

static const char *NVS_KEY_ACTIVE_INDEX = "activeIdx";
static const char *NVS_KEY_TX_SETTINGS  = "txSettings";
static const char *NVS_KEY_UI_ACCENT    = "uiAccent";
static const char *NVS_KEY_MODEL_CATALOG = "modelCatalog";
static bool activeModelStorageHealthy = true;
static RadioControlSettings radioControlSettings;
static bool radioControlSettingsReady = false;

// "model" + a zero-based slot number (0-19) remains within the NVS
// 15-character key limit.
static void buildModelKey(uint8_t index, char *out, size_t outSize) {
    // index is expected to already be clamped to [1, MODEL_COUNT_MAX]
    // by the caller. We store using (index - 1), so model index 1 is
    // "model0" and model index 20 is "model19".
    snprintf(out, outSize, "model%u", (unsigned)(index - 1));
}

static void buildBackupKey(const char *key, char *out, size_t outSize) {
    snprintf(out, outSize, "%sB", key);
}

static bool removeModelStorageSlot(uint8_t index) {
    char key[16];
    char backupKey[17];
    buildModelKey(index, key, sizeof(key));
    buildBackupKey(key, backupKey, sizeof(backupKey));

    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, /*readOnly=*/false)) return false;
    bool ok = true;
    if (prefs.isKey(key)) ok = prefs.remove(key) && ok;
    if (prefs.isKey(backupKey)) ok = prefs.remove(backupKey) && ok;
    prefs.end();
    return ok;
}

// ==========================================================
// STORAGE WRAPPER
//
// This is the on-flash envelope around a ModelConfig or a
// TransmitterSettings. It is intentionally NOT declared in
// Types.h: Types.h holds shared runtime structs used across
// modules, while this wrapper is purely a ModelManager storage
// implementation detail. Keeping it file-local means changing
// the storage format later never requires touching Types.h or
// any other module.
// ==========================================================

#define STORAGE_MAGIC 0x52435458UL // 'R' 'C' 'T' 'X' as a 32-bit magic

template <typename Payload>
struct StorageBlob {
    uint32_t magic;
    uint8_t version;
    Payload payload;
    uint32_t checksum;
};

static_assert(
    std::is_trivially_copyable<ModelConfig>::value,
    "ModelConfig NVS payload must remain trivially copyable"
);
static_assert(
    std::is_trivially_copyable<TransmitterSettings>::value,
    "TransmitterSettings NVS payload must remain trivially copyable"
);

// Exact model payload used by storage version 2. New fields are appended to
// ModelConfig, so this definition allows a one-time migration without losing
// names, calibration, routing, endpoints, trim, expo, or rate settings.
struct ModelConfigV2 {
    char name[16];
    ChannelConfig channels[CRSF_CHANNEL_COUNT];
    StickCalibration calibration;
    uint8_t steeringDeadZonePercent;
    uint8_t throttleDeadZonePercent;
};

// Exact model payload used by storage version 3. Version 4 appends the
// throttle-hold configuration while preserving all earlier fields.
struct ModelConfigV3 {
    char name[16];
    ChannelConfig channels[CRSF_CHANNEL_COUNT];
    StickCalibration calibration;
    uint8_t steeringDeadZonePercent;
    uint8_t throttleDeadZonePercent;
    FailsafeConfig failsafe;
    ThrottleCurveConfigV13 throttleCurve;
    ModelMixConfig mixes[MODEL_MIX_COUNT];
};

// Exact model payload used by storage version 4. Version 5 appends steering
// speed while retaining all v4 throttle-hold data.
struct ModelConfigV4 {
    char name[16];
    ChannelConfig channels[CRSF_CHANNEL_COUNT];
    StickCalibration calibration;
    uint8_t steeringDeadZonePercent;
    uint8_t throttleDeadZonePercent;
    FailsafeConfig failsafe;
    ThrottleCurveConfigV13 throttleCurve;
    ModelMixConfig mixes[MODEL_MIX_COUNT];
    ThrottleHoldConfig throttleHold;
};

// Exact model payload used by storage version 5. Version 6 appends the
// per-model session timer configuration.
struct ModelConfigV5 {
    char name[16];
    ChannelConfig channels[CRSF_CHANNEL_COUNT];
    StickCalibration calibration;
    uint8_t steeringDeadZonePercent;
    uint8_t throttleDeadZonePercent;
    FailsafeConfig failsafe;
    ThrottleCurveConfigV13 throttleCurve;
    ModelMixConfig mixes[MODEL_MIX_COUNT];
    ThrottleHoldConfig throttleHold;
    SteeringSpeedConfig steeringSpeed;
};

// Exact model payload used by storage version 6. Version 7 adds only the
// runtime mirror of the global physical input layout.
struct ModelConfigV6 {
    char name[16];
    ChannelConfig channels[CRSF_CHANNEL_COUNT];
    StickCalibration calibration;
    uint8_t steeringDeadZonePercent;
    uint8_t throttleDeadZonePercent;
    FailsafeConfig failsafe;
    ThrottleCurveConfigV13 throttleCurve;
    ModelMixConfig mixes[MODEL_MIX_COUNT];
    ThrottleHoldConfig throttleHold;
    SteeringSpeedConfig steeringSpeed;
    ModelTimerConfig timer;
};

// Exact model payload stored by SourceTX storage generation 8. Generation 9
// appends BrakeAbsConfig and preserves every existing model field.
struct ModelConfigV8 {
    char name[16];
    ChannelConfig channels[CRSF_CHANNEL_COUNT];
    StickCalibration calibration;
    uint8_t steeringDeadZonePercent;
    uint8_t throttleDeadZonePercent;
    FailsafeConfig failsafe;
    ThrottleCurveConfigV13 throttleCurve;
    ModelMixConfig mixes[MODEL_MIX_COUNT];
    ThrottleHoldConfig throttleHold;
    SteeringSpeedConfig steeringSpeed;
    ModelTimerConfig timer;
    bool inputAxesSwapped;
};

// Exact payload stored by generation 9. Generation 10 appends the drive
// profile bank and dynamic 4WS configuration.
struct ModelConfigV9 {
    char name[16];
    ChannelConfig channels[CRSF_CHANNEL_COUNT];
    StickCalibration calibration;
    uint8_t steeringDeadZonePercent;
    uint8_t throttleDeadZonePercent;
    FailsafeConfig failsafe;
    ThrottleCurveConfigV13 throttleCurve;
    ModelMixConfig mixes[MODEL_MIX_COUNT];
    ThrottleHoldConfig throttleHold;
    SteeringSpeedConfig steeringSpeed;
    ModelTimerConfig timer;
    bool inputAxesSwapped;
    BrakeAbsConfig brakeAbs;
};

// Exact payload stored by generation 10. Generation 11 appends the vehicle
// description and a second independent model timer.
struct ModelConfigV10 {
    char name[16];
    ChannelConfig channels[CRSF_CHANNEL_COUNT];
    StickCalibration calibration;
    uint8_t steeringDeadZonePercent;
    uint8_t throttleDeadZonePercent;
    FailsafeConfig failsafe;
    ThrottleCurveConfigV13 throttleCurve;
    ModelMixConfig mixes[MODEL_MIX_COUNT];
    ThrottleHoldConfig throttleHold;
    SteeringSpeedConfig steeringSpeed;
    ModelTimerConfig timer;
    bool inputAxesSwapped;
    BrakeAbsConfig brakeAbs;
    DriveProfileSet driveProfiles;
    FourWheelSteerConfig fourWheelSteer;
};

// Exact payload stored by generation 11. Generation 12 adds the selectable
// vehicle artwork while retaining the new description and dual timers.
struct ModelConfigV11 {
    char name[16];
    ChannelConfig channels[CRSF_CHANNEL_COUNT];
    StickCalibration calibration;
    uint8_t steeringDeadZonePercent;
    uint8_t throttleDeadZonePercent;
    FailsafeConfig failsafe;
    ThrottleCurveConfigV13 throttleCurve;
    ModelMixConfig mixes[MODEL_MIX_COUNT];
    ThrottleHoldConfig throttleHold;
    SteeringSpeedConfig steeringSpeed;
    ModelTimerConfig timer;
    bool inputAxesSwapped;
    BrakeAbsConfig brakeAbs;
    DriveProfileSet driveProfiles;
    FourWheelSteerConfig fourWheelSteer;
    char vehicleDescription[32];
    ModelTimerConfig timer2;
};

// Exact global settings payload stored by SourceTX v0.15/v0.16. Transmitter
// settings share the storage envelope version with models, so payload size and
// this explicit legacy struct provide the migration discriminator.
struct TransmitterSettingsV6 {
    uint8_t activeModelIndex;
    BatteryType batteryType;
    bool batteryWarningsEnabled;
    uint16_t batteryLowMvPerCell;
    uint16_t batteryCriticalMvPerCell;
    uint8_t displayBrightnessPercent;
    uint8_t displayTimeoutMinutes;
};

// Simple additive checksum. This is not cryptographic -- it only
// needs to catch power-loss-during-write / uninitialized-flash
// corruption, not adversarial tampering, so a fast sum is enough
// and keeps this off the CRSF-critical path entirely (this code
// never runs on core 0 anyway).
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

// Writes `payload` to NVS key `key`, wrapped with magic/version/checksum.
// Returns true on success.
template <typename Payload>
static bool writeBlob(
    Preferences &prefs,
    const char *key,
    const Payload &payload,
    uint8_t storageVersion
) {
    StorageBlob<Payload> blob;
    blob.magic = STORAGE_MAGIC;
    blob.version = storageVersion;
    blob.payload = payload;
    blob.checksum = computePayloadChecksum(blob);

    // Preserve the last known-good record before replacing the primary.
    StorageBlob<Payload> previous;
    const bool previousEnvelopeValid =
        prefs.getBytesLength(key) == sizeof(previous) &&
        prefs.getBytes(key, &previous, sizeof(previous)) == sizeof(previous) &&
        previous.magic == STORAGE_MAGIC &&
        previous.checksum == computePayloadChecksum(previous);
    const bool previousCurrent =
        previousEnvelopeValid && previous.version == storageVersion;

    // Preferences/NVS already wear-levels physical sectors, but avoiding a
    // logically identical transaction also avoids needless journal entries,
    // backup writes, verification reads, and UI stalls.
    if (
        previousCurrent &&
        memcmp(&previous.payload, &payload, sizeof(Payload)) == 0
    ) {
        return true;
    }

    const StorageBlob<Payload> &recovery = previousEnvelopeValid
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

    StorageBlob<Payload> verify;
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

// Reads and validates NVS key `key` into `outPayload`. Returns
// true only if the stored blob existed, matched STORAGE_MAGIC,
// matched `expectedVersion`, and passed the checksum.
// On any failure, `outPayload` is left untouched -- caller is
// responsible for falling back to a default.
template <typename Payload>
static bool readBlobAtKey(
    Preferences &prefs,
    const char *key,
    Payload &outPayload,
    uint8_t expectedVersion
) {
    StorageBlob<Payload> blob;

    size_t expectedSize = sizeof(blob);
    size_t storedSize = prefs.getBytesLength(key);

    if (storedSize != expectedSize) {
        // Missing key returns 0 here; a size mismatch means either
        // nothing was ever saved, or a firmware/struct layout change
        // happened without a version bump. Either way, don't trust it.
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
        (prefs.getBytesLength(key) != 0 || prefs.getBytesLength(backupKey) != 0)
    ) {
        StorageHealth_noteValidationFailure();
    }
    return false;
}

static void copyModelV13Fields(
    const ModelConfigV13 &stored,
    uint8_t index,
    ModelConfig &out
) {
    out = ModelManager_createDefaultModel(index);
    memcpy(out.name, stored.name, sizeof(out.name));
    out.name[sizeof(out.name) - 1] = '\0';
    memcpy(out.channels, stored.channels, sizeof(out.channels));
    out.calibration = stored.calibration;
    out.steeringDeadZonePercent = stored.steeringDeadZonePercent;
    out.throttleDeadZonePercent = stored.throttleDeadZonePercent;
    out.failsafe = stored.failsafe;
    memcpy(out.mixes, stored.mixes, sizeof(out.mixes));
    out.throttleHold = stored.throttleHold;
    out.steeringSpeed = stored.steeringSpeed;
    out.timer = stored.timer;
    out.inputAxesSwapped = stored.inputAxesSwapped;
    out.brakeAbs = stored.brakeAbs;
    out.driveProfiles = stored.driveProfiles;
    out.fourWheelSteer = stored.fourWheelSteer;
    memcpy(
        out.vehicleDescription,
        stored.vehicleDescription,
        sizeof(out.vehicleDescription)
    );
    out.vehicleDescription[sizeof(out.vehicleDescription) - 1] = '\0';
    out.timer2 = stored.timer2;
    out.imageId = stored.imageId;
}

static bool readModelBlob(
    Preferences &prefs,
    const char *key,
    uint8_t index,
    ModelConfig &out,
    bool &migrated
) {
    migrated = false;
    // Model payloads require an exact current-version match here. Appended
    // fields can fit inside old tail padding, so sizeof alone is not a safe
    // way to distinguish v3 from v4.
    if (prefs.getBytesLength(key) == sizeof(StorageBlob<ModelConfig>)) {
        StorageBlob<ModelConfig> currentBlob;
        if (
            prefs.getBytes(key, &currentBlob, sizeof(currentBlob)) ==
                sizeof(currentBlob) &&
            currentBlob.magic == STORAGE_MAGIC &&
            currentBlob.checksum == computePayloadChecksum(currentBlob)
        ) {
            if (currentBlob.version == MODEL_MANAGER_STORAGE_VERSION) {
                out = currentBlob.payload;
                migrated =
                    ThrottleCurveUtils_sanitizePower(out.throttleCurve);
                return true;
            }
        }
    }

    // Generations 12 and 13 share the old combined five-point payload size.
    // Version 12 used signed output points; version 13 stored power magnitude.
    if (prefs.getBytesLength(key) == sizeof(StorageBlob<ModelConfigV13>)) {
        StorageBlob<ModelConfigV13> oldBlob;
        if (
            prefs.getBytes(key, &oldBlob, sizeof(oldBlob)) == sizeof(oldBlob) &&
            oldBlob.magic == STORAGE_MAGIC &&
            (oldBlob.version == 12 || oldBlob.version == 13) &&
            oldBlob.checksum == computePayloadChecksum(oldBlob)
        ) {
            copyModelV13Fields(oldBlob.payload, index, out);
            if (oldBlob.version == 13) {
                ThrottleCurveUtils_migrateCombinedPower(
                    oldBlob.payload.throttleCurve.enabled,
                    oldBlob.payload.throttleCurve.points,
                    out.throttleCurve
                );
            } else {
                ThrottleCurveUtils_migrateLegacySigned(
                    oldBlob.payload.throttleCurve.enabled,
                    oldBlob.payload.throttleCurve.points,
                    out.throttleCurve
                );
            }
            migrated = true;
            return true;
        }
    }

    if (prefs.getBytesLength(key) == sizeof(StorageBlob<ModelConfigV11>)) {
        StorageBlob<ModelConfigV11> oldBlob;
        if (
            prefs.getBytes(key, &oldBlob, sizeof(oldBlob)) == sizeof(oldBlob) &&
            oldBlob.magic == STORAGE_MAGIC &&
            oldBlob.version == 11 &&
            oldBlob.checksum == computePayloadChecksum(oldBlob)
        ) {
            out = ModelManager_createDefaultModel(index);
            memcpy(out.name, oldBlob.payload.name, sizeof(out.name));
            out.name[sizeof(out.name) - 1] = '\0';
            memcpy(out.channels, oldBlob.payload.channels, sizeof(out.channels));
            out.calibration = oldBlob.payload.calibration;
            out.steeringDeadZonePercent = oldBlob.payload.steeringDeadZonePercent;
            out.throttleDeadZonePercent = oldBlob.payload.throttleDeadZonePercent;
            out.failsafe = oldBlob.payload.failsafe;
            ThrottleCurveUtils_migrateLegacySigned(
                oldBlob.payload.throttleCurve.enabled,
                oldBlob.payload.throttleCurve.points,
                out.throttleCurve
            );
            memcpy(out.mixes, oldBlob.payload.mixes, sizeof(out.mixes));
            out.throttleHold = oldBlob.payload.throttleHold;
            out.steeringSpeed = oldBlob.payload.steeringSpeed;
            out.timer = oldBlob.payload.timer;
            out.inputAxesSwapped = oldBlob.payload.inputAxesSwapped;
            out.brakeAbs = oldBlob.payload.brakeAbs;
            out.driveProfiles = oldBlob.payload.driveProfiles;
            out.fourWheelSteer = oldBlob.payload.fourWheelSteer;
            memcpy(
                out.vehicleDescription,
                oldBlob.payload.vehicleDescription,
                sizeof(out.vehicleDescription)
            );
            out.vehicleDescription[sizeof(out.vehicleDescription) - 1] = '\0';
            out.timer2 = oldBlob.payload.timer2;
            out.imageId = MODEL_IMAGE_BUGGY;
            migrated = true;
            return true;
        }
    }

    if (prefs.getBytesLength(key) == sizeof(StorageBlob<ModelConfigV10>)) {
        StorageBlob<ModelConfigV10> oldBlob;
        if (
            prefs.getBytes(key, &oldBlob, sizeof(oldBlob)) == sizeof(oldBlob) &&
            oldBlob.magic == STORAGE_MAGIC &&
            oldBlob.version == 10 &&
            oldBlob.checksum == computePayloadChecksum(oldBlob)
        ) {
            out = ModelManager_createDefaultModel(index);
            memcpy(out.name, oldBlob.payload.name, sizeof(out.name));
            out.name[sizeof(out.name) - 1] = '\0';
            memcpy(out.channels, oldBlob.payload.channels, sizeof(out.channels));
            out.calibration = oldBlob.payload.calibration;
            out.steeringDeadZonePercent = oldBlob.payload.steeringDeadZonePercent;
            out.throttleDeadZonePercent = oldBlob.payload.throttleDeadZonePercent;
            out.failsafe = oldBlob.payload.failsafe;
            ThrottleCurveUtils_migrateLegacySigned(
                oldBlob.payload.throttleCurve.enabled,
                oldBlob.payload.throttleCurve.points,
                out.throttleCurve
            );
            memcpy(out.mixes, oldBlob.payload.mixes, sizeof(out.mixes));
            out.throttleHold = oldBlob.payload.throttleHold;
            out.steeringSpeed = oldBlob.payload.steeringSpeed;
            out.timer = oldBlob.payload.timer;
            out.inputAxesSwapped = oldBlob.payload.inputAxesSwapped;
            out.brakeAbs = oldBlob.payload.brakeAbs;
            out.driveProfiles = oldBlob.payload.driveProfiles;
            out.fourWheelSteer = oldBlob.payload.fourWheelSteer;
            migrated = true;
            return true;
        }
    }

    if (prefs.getBytesLength(key) == sizeof(StorageBlob<ModelConfigV9>)) {
        StorageBlob<ModelConfigV9> oldBlob;
        if (
            prefs.getBytes(key, &oldBlob, sizeof(oldBlob)) == sizeof(oldBlob) &&
            oldBlob.magic == STORAGE_MAGIC &&
            oldBlob.version == 9 &&
            oldBlob.checksum == computePayloadChecksum(oldBlob)
        ) {
            out = ModelManager_createDefaultModel(index);
            memcpy(out.name, oldBlob.payload.name, sizeof(out.name));
            out.name[sizeof(out.name) - 1] = '\0';
            memcpy(out.channels, oldBlob.payload.channels, sizeof(out.channels));
            out.calibration = oldBlob.payload.calibration;
            out.steeringDeadZonePercent = oldBlob.payload.steeringDeadZonePercent;
            out.throttleDeadZonePercent = oldBlob.payload.throttleDeadZonePercent;
            out.failsafe = oldBlob.payload.failsafe;
            ThrottleCurveUtils_migrateLegacySigned(
                oldBlob.payload.throttleCurve.enabled,
                oldBlob.payload.throttleCurve.points,
                out.throttleCurve
            );
            memcpy(out.mixes, oldBlob.payload.mixes, sizeof(out.mixes));
            out.throttleHold = oldBlob.payload.throttleHold;
            out.steeringSpeed = oldBlob.payload.steeringSpeed;
            out.timer = oldBlob.payload.timer;
            out.inputAxesSwapped = oldBlob.payload.inputAxesSwapped;
            out.brakeAbs = oldBlob.payload.brakeAbs;
            migrated = true;
            return true;
        }
    }

    if (prefs.getBytesLength(key) == sizeof(StorageBlob<ModelConfigV8>)) {
        StorageBlob<ModelConfigV8> oldBlob;
        if (
            prefs.getBytes(key, &oldBlob, sizeof(oldBlob)) == sizeof(oldBlob) &&
            oldBlob.magic == STORAGE_MAGIC &&
            oldBlob.checksum == computePayloadChecksum(oldBlob)
        ) {
            if (oldBlob.version == 8) {
                out = ModelManager_createDefaultModel(index);
                memcpy(out.name, oldBlob.payload.name, sizeof(out.name));
                out.name[sizeof(out.name) - 1] = '\0';
                memcpy(out.channels, oldBlob.payload.channels, sizeof(out.channels));
                out.calibration = oldBlob.payload.calibration;
                out.steeringDeadZonePercent =
                    oldBlob.payload.steeringDeadZonePercent;
                out.throttleDeadZonePercent =
                    oldBlob.payload.throttleDeadZonePercent;
                out.failsafe = oldBlob.payload.failsafe;
                ThrottleCurveUtils_migrateLegacySigned(
                    oldBlob.payload.throttleCurve.enabled,
                    oldBlob.payload.throttleCurve.points,
                    out.throttleCurve
                );
                memcpy(out.mixes, oldBlob.payload.mixes, sizeof(out.mixes));
                out.throttleHold = oldBlob.payload.throttleHold;
                out.steeringSpeed = oldBlob.payload.steeringSpeed;
                out.timer = oldBlob.payload.timer;
                out.inputAxesSwapped = oldBlob.payload.inputAxesSwapped;
                migrated = true;
                return true;
            }
            if (oldBlob.version == 7) {
                out = ModelManager_createDefaultModel(index);
                memcpy(out.name, oldBlob.payload.name, sizeof(out.name));
                out.name[sizeof(out.name) - 1] = '\0';
                out.timer = oldBlob.payload.timer;
                migrated = true;
                return true;
            }
        }
    }

    if (prefs.getBytesLength(key) == sizeof(StorageBlob<ModelConfigV6>)) {
        StorageBlob<ModelConfigV6> oldBlob;
        if (
            prefs.getBytes(key, &oldBlob, sizeof(oldBlob)) == sizeof(oldBlob) &&
            oldBlob.magic == STORAGE_MAGIC &&
            oldBlob.version == 6 &&
            oldBlob.checksum == computePayloadChecksum(oldBlob)
        ) {
            out = ModelManager_createDefaultModel(index);
            memcpy(out.name, oldBlob.payload.name, sizeof(out.name));
            out.name[sizeof(out.name) - 1] = '\0';
            memcpy(out.channels, oldBlob.payload.channels, sizeof(out.channels));
            out.calibration = oldBlob.payload.calibration;
            out.steeringDeadZonePercent = oldBlob.payload.steeringDeadZonePercent;
            out.throttleDeadZonePercent = oldBlob.payload.throttleDeadZonePercent;
            out.failsafe = oldBlob.payload.failsafe;
            ThrottleCurveUtils_migrateLegacySigned(
                oldBlob.payload.throttleCurve.enabled,
                oldBlob.payload.throttleCurve.points,
                out.throttleCurve
            );
            memcpy(out.mixes, oldBlob.payload.mixes, sizeof(out.mixes));
            out.throttleHold = oldBlob.payload.throttleHold;
            out.steeringSpeed = oldBlob.payload.steeringSpeed;
            out.timer = oldBlob.payload.timer;
            out.inputAxesSwapped = false;
            migrated = true;
            return true;
        }
    }

    if (prefs.getBytesLength(key) == sizeof(StorageBlob<ModelConfigV5>)) {
        StorageBlob<ModelConfigV5> oldBlob;
        if (
            prefs.getBytes(key, &oldBlob, sizeof(oldBlob)) == sizeof(oldBlob) &&
            oldBlob.magic == STORAGE_MAGIC &&
            oldBlob.version == 5 &&
            oldBlob.checksum == computePayloadChecksum(oldBlob)
        ) {
            out = ModelManager_createDefaultModel(index);
            memcpy(out.name, oldBlob.payload.name, sizeof(out.name));
            out.name[sizeof(out.name) - 1] = '\0';
            memcpy(out.channels, oldBlob.payload.channels, sizeof(out.channels));
            out.calibration = oldBlob.payload.calibration;
            out.steeringDeadZonePercent =
                oldBlob.payload.steeringDeadZonePercent;
            out.throttleDeadZonePercent =
                oldBlob.payload.throttleDeadZonePercent;
            out.failsafe = oldBlob.payload.failsafe;
            ThrottleCurveUtils_migrateLegacySigned(
                oldBlob.payload.throttleCurve.enabled,
                oldBlob.payload.throttleCurve.points,
                out.throttleCurve
            );
            memcpy(out.mixes, oldBlob.payload.mixes, sizeof(out.mixes));
            out.throttleHold = oldBlob.payload.throttleHold;
            out.steeringSpeed = oldBlob.payload.steeringSpeed;
            migrated = true;
            return true;
        }
    }

    if (prefs.getBytesLength(key) == sizeof(StorageBlob<ModelConfigV4>)) {
        StorageBlob<ModelConfigV4> oldBlob;
        if (
            prefs.getBytes(key, &oldBlob, sizeof(oldBlob)) == sizeof(oldBlob) &&
            oldBlob.magic == STORAGE_MAGIC &&
            oldBlob.version == 4 &&
            oldBlob.checksum == computePayloadChecksum(oldBlob)
        ) {
            out = ModelManager_createDefaultModel(index);
            memcpy(out.name, oldBlob.payload.name, sizeof(out.name));
            out.name[sizeof(out.name) - 1] = '\0';
            memcpy(out.channels, oldBlob.payload.channels, sizeof(out.channels));
            out.calibration = oldBlob.payload.calibration;
            out.steeringDeadZonePercent =
                oldBlob.payload.steeringDeadZonePercent;
            out.throttleDeadZonePercent =
                oldBlob.payload.throttleDeadZonePercent;
            out.failsafe = oldBlob.payload.failsafe;
            ThrottleCurveUtils_migrateLegacySigned(
                oldBlob.payload.throttleCurve.enabled,
                oldBlob.payload.throttleCurve.points,
                out.throttleCurve
            );
            memcpy(out.mixes, oldBlob.payload.mixes, sizeof(out.mixes));
            out.throttleHold = oldBlob.payload.throttleHold;
            migrated = true;
            return true;
        }
    }

    if (prefs.getBytesLength(key) == sizeof(StorageBlob<ModelConfigV3>)) {
        StorageBlob<ModelConfigV3> oldBlob;
        if (
            prefs.getBytes(key, &oldBlob, sizeof(oldBlob)) == sizeof(oldBlob) &&
            oldBlob.magic == STORAGE_MAGIC &&
            oldBlob.version == 3 &&
            oldBlob.checksum == computePayloadChecksum(oldBlob)
        ) {
            out = ModelManager_createDefaultModel(index);
            memcpy(out.name, oldBlob.payload.name, sizeof(out.name));
            out.name[sizeof(out.name) - 1] = '\0';
            memcpy(out.channels, oldBlob.payload.channels, sizeof(out.channels));
            out.calibration = oldBlob.payload.calibration;
            out.steeringDeadZonePercent =
                oldBlob.payload.steeringDeadZonePercent;
            out.throttleDeadZonePercent =
                oldBlob.payload.throttleDeadZonePercent;
            out.failsafe = oldBlob.payload.failsafe;
            ThrottleCurveUtils_migrateLegacySigned(
                oldBlob.payload.throttleCurve.enabled,
                oldBlob.payload.throttleCurve.points,
                out.throttleCurve
            );
            memcpy(out.mixes, oldBlob.payload.mixes, sizeof(out.mixes));
            migrated = true;
            return true;
        }
    }

    if (prefs.getBytesLength(key) != sizeof(StorageBlob<ModelConfigV2>)) {
        return false;
    }

    StorageBlob<ModelConfigV2> oldBlob;
    if (prefs.getBytes(key, &oldBlob, sizeof(oldBlob)) != sizeof(oldBlob)) {
        return false;
    }
    if (
        oldBlob.magic != STORAGE_MAGIC ||
        oldBlob.version != 2 ||
        oldBlob.checksum != computePayloadChecksum(oldBlob)
    ) {
        return false;
    }

    out = ModelManager_createDefaultModel(index);
    memcpy(out.name, oldBlob.payload.name, sizeof(out.name));
    out.name[sizeof(out.name) - 1] = '\0';
    memcpy(out.channels, oldBlob.payload.channels, sizeof(out.channels));
    out.calibration = oldBlob.payload.calibration;
    out.steeringDeadZonePercent = oldBlob.payload.steeringDeadZonePercent;
    out.throttleDeadZonePercent = oldBlob.payload.throttleDeadZonePercent;
    migrated = true;
    return true;
}

static bool readModelBlobWithBackup(
    Preferences &prefs,
    const char *key,
    uint8_t index,
    ModelConfig &out,
    bool &migrated
) {
    if (readModelBlob(prefs, key, index, out, migrated)) {
        StorageHealth_noteRead();
        return true;
    }

    char backupKey[17];
    buildBackupKey(key, backupKey, sizeof(backupKey));
    if (readModelBlob(prefs, backupKey, index, out, migrated)) {
        StorageHealth_noteRecovery();
        StorageHealth_noteRead();
        DEBUG_PRINTF("[MODEL] Recovered slot %u from backup\n", index);
        return true;
    }
    if (prefs.getBytesLength(key) != 0 || prefs.getBytesLength(backupKey) != 0) {
        StorageHealth_noteValidationFailure();
    }
    return false;
}

// ==========================================================
// SAFE INDEX HELPER
// ==========================================================

static uint8_t clampModelIndex(uint8_t index) {
    if (index < 1) return 1;
    if (index > MODEL_COUNT_MAX) return MODEL_COUNT_MAX;
    return index;
}

static void ensureRadioControlSettings(
    const ModelConfig &migrationSeed,
    bool legacyCalibrationLayout = false
) {
    if (radioControlSettingsReady) return;
    if (RadioControlSettingsStore_load(radioControlSettings)) {
        radioControlSettingsReady = true;
        SharedState_setRadioControlSettings(radioControlSettings);
        InputManager_configureRadioInputs(radioControlSettings);
        return;
    }

    radioControlSettings = RadioControlSettingsStore_defaults();

    // v0.21-v0.53 stored calibration axes swapped when CH1/CH2 output routing
    // was exchanged. Recover those physical calibration values once, but do
    // not preserve the faulty inference as a live input-layout setting.
    const bool legacyStorageSwap = legacyCalibrationLayout &&
        migrationSeed.channels[0].source == SRC_AUX_2 &&
        migrationSeed.channels[1].source == SRC_AUX_1;
    const bool swapPins = !legacyCalibrationLayout &&
        migrationSeed.inputAxesSwapped;
    radioControlSettings.inputs[0].gpio = swapPins
        ? PIN_THROTTLE
        : PIN_STEERING;
    radioControlSettings.inputs[1].gpio = swapPins
        ? PIN_STEERING
        : PIN_THROTTLE;

    RadioInputSlotSettings &steering = radioControlSettings.inputs[0];
    RadioInputSlotSettings &throttle = radioControlSettings.inputs[1];
    const StickCalibration &cal = migrationSeed.calibration;
    steering.minimum = legacyStorageSwap ? cal.throttle_min : cal.steering_min;
    steering.center = legacyStorageSwap
        ? cal.throttle_center
        : cal.steering_center;
    steering.maximum = legacyStorageSwap ? cal.throttle_max : cal.steering_max;
    steering.deadZonePercent = legacyStorageSwap
        ? migrationSeed.throttleDeadZonePercent
        : migrationSeed.steeringDeadZonePercent;
    throttle.minimum = legacyStorageSwap ? cal.steering_min : cal.throttle_min;
    throttle.center = legacyStorageSwap
        ? cal.steering_center
        : cal.throttle_center;
    throttle.maximum = legacyStorageSwap ? cal.steering_max : cal.throttle_max;
    throttle.deadZonePercent = legacyStorageSwap
        ? migrationSeed.steeringDeadZonePercent
        : migrationSeed.throttleDeadZonePercent;
    RadioControlSettingsStore_sanitize(radioControlSettings);
    RadioControlSettingsStore_save(radioControlSettings);
    radioControlSettingsReady = true;
    SharedState_setRadioControlSettings(radioControlSettings);
    InputManager_configureRadioInputs(radioControlSettings);
    DEBUG_PRINTLN("[MODEL] Migrated global radio control profile");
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

    // Older firmware reserved these bytes as zero. Treat an invalid threshold
    // pair as a one-time migration to safe defaults rather than as a request
    // to disable alarms.
    if (
        settings.batteryLowMvPerCell < 3300 ||
        settings.batteryLowMvPerCell > 4000 ||
        settings.batteryCriticalMvPerCell < 3000 ||
        settings.batteryCriticalMvPerCell > 3800 ||
        settings.batteryCriticalMvPerCell >= settings.batteryLowMvPerCell
    ) {
        settings.batteryWarningsEnabled = true;
        settings.batteryLowMvPerCell = 3550;
        settings.batteryCriticalMvPerCell = 3400;
    }
    // v0.13 stored two zeroed reserved bytes at these offsets. An invalid
    // brightness therefore identifies the one-time display-settings migration.
    if (
        settings.displayBrightnessPercent < 20 ||
        settings.displayBrightnessPercent > 100
    ) {
        settings.displayBrightnessPercent = 80;
        settings.displayTimeoutMinutes = 5;
    } else if (
        settings.displayTimeoutMinutes != 0 &&
        settings.displayTimeoutMinutes != 1 &&
        settings.displayTimeoutMinutes != 2 &&
        settings.displayTimeoutMinutes != 5 &&
        settings.displayTimeoutMinutes != 10
    ) {
        settings.displayTimeoutMinutes = 5;
    }

    if (settings.unitSystem > UNIT_SYSTEM_IMPERIAL) {
        settings.unitSystem = UNIT_SYSTEM_METRIC;
    }
    if (
        settings.bootSplashSeconds < 2 ||
        settings.bootSplashSeconds > 4
    ) {
        settings.bootSplashSeconds = 2;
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
        settings.inactivityAlarmMinutes = 10;
    }
    if (settings.soundVolumePercent > 100) {
        settings.soundVolumePercent = 70;
    }
    if (settings.vibrationStrengthPercent > 100) {
        settings.vibrationStrengthPercent = 70;
    }
    if (settings.switchAFunction > SWITCH_FUNCTION_DRIVE_PROFILE) {
        settings.switchAFunction = SWITCH_FUNCTION_NONE;
    }
    if (settings.switchBFunction > SWITCH_FUNCTION_DRIVE_PROFILE) {
        settings.switchBFunction = SWITCH_FUNCTION_NONE;
    }
    return memcmp(&before, &settings, sizeof(settings)) != 0;
}

// ==========================================================
// DEFAULT FACTORIES
// ==========================================================

ModelConfig ModelManager_createDefaultModel(uint8_t index) {
    ModelConfig model = SharedState_defaultModel();

    index = clampModelIndex(index);

    snprintf(model.name, sizeof(model.name), "MODEL %02d", index);

    // New radios are intentionally unassigned. Channel Map is the only place
    // that creates a physical/touch input and binds it to an output.
    for (int i = 0; i < CRSF_CHANNEL_COUNT; i++) {
        model.channels[i].source = SRC_NONE;
    }

    model.calibration = SharedState_defaultCalibration();
    model.steeringDeadZonePercent = 2;
    model.throttleDeadZonePercent = 2;

    if (radioControlSettingsReady) {
        ModelManager_applyRadioControlSettings(model);
    }

    return model;
}

TransmitterSettings ModelManager_createDefaultTransmitterSettings() {
    TransmitterSettings settings;
    settings.activeModelIndex = 1;
    settings.batteryType = BATTERY_TYPE_AUTO;
    settings.batteryWarningsEnabled = true;
    settings.batteryLowMvPerCell = 3550;
    settings.batteryCriticalMvPerCell = 3400;
    settings.displayBrightnessPercent = 80;
    settings.displayTimeoutMinutes = 5;
    settings.unitSystem = UNIT_SYSTEM_METRIC;
    settings.bootSplashEnabled = true;
    settings.bootSplashSeconds = 2;
    settings.themeMode = UI_THEME_DARK;
    settings.timerAlarmEnabled = true;
    settings.telemetryAlarmsEnabled = true;
    settings.inactivityAlarmMinutes = 10;
    settings.soundEnabled = true;
    settings.soundVolumePercent = 70;
    settings.vibrationEnabled = true;
    settings.vibrationStrengthPercent = 70;
    settings.keyFeedbackEnabled = true;
    settings.switchAFunction = SWITCH_FUNCTION_NONE;
    settings.switchBFunction = SWITCH_FUNCTION_NONE;
    return settings;
}

RadioControlSettings ModelManager_getRadioControlSettings() {
    if (!radioControlSettingsReady) {
        const ModelConfig seed = SharedState_defaultModel();
        ensureRadioControlSettings(seed);
    }
    return radioControlSettings;
}

bool ModelManager_saveRadioControlSettings(
    const RadioControlSettings &settings
) {
    RadioControlSettings sanitized = settings;
    RadioControlSettingsStore_sanitize(sanitized);
    if (!RadioControlSettingsStore_save(sanitized)) return false;
    radioControlSettings = sanitized;
    radioControlSettingsReady = true;
    SharedState_setRadioControlSettings(radioControlSettings);
    InputManager_configureRadioInputs(radioControlSettings);
    DEBUG_PRINTLN("[MODEL] Saved global radio control profile");
    return true;
}

void ModelManager_applyRadioControlSettings(ModelConfig &model) {
    if (!radioControlSettingsReady) ensureRadioControlSettings(model);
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

// ==========================================================
// EXPLICIT LOAD / SAVE BY SLOT
// ==========================================================

bool ModelManager_loadModelFromStorage(uint8_t index, ModelConfig &out) {
    index = clampModelIndex(index);

    char key[16];
    buildModelKey(index, key, sizeof(key));

    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, /*readOnly=*/true)) {
        DEBUG_PRINTLN("[MODEL] Preferences.begin (read) failed, using default");
        out = ModelManager_createDefaultModel(index);
        return false;
    }

    ModelConfig loaded;
    bool migrated = false;
    bool ok = readModelBlobWithBackup(prefs, key, index, loaded, migrated);
    prefs.end();

    if (!ok) {
        DEBUG_PRINTF("[MODEL] Slot %u missing/corrupt, using default\n", index);
        out = ModelManager_createDefaultModel(index);
        ensureRadioControlSettings(out);
        ModelManager_applyRadioControlSettings(out);

        // Self-heal: persist the default so the slot is valid next boot.
        ModelManager_saveModelToStorage(index, out);
        return false;
    }

    out = loaded;
    ensureRadioControlSettings(out, migrated);
    ModelManager_applyRadioControlSettings(out);
    if (migrated) {
        DEBUG_PRINTF(
            "[MODEL] Migrated slot %u to storage v%u\n",
            index,
            MODEL_MANAGER_STORAGE_VERSION
        );
        ModelManager_saveModelToStorage(index, out);
    }
    return true;
}

void ModelManager_loadAllModels(ModelConfig outModels[MODEL_COUNT_MAX]) {
    if (outModels == nullptr) return;

    const uint8_t modelCount = ModelManager_getModelCount();
    Preferences prefs;
    const bool storageReady = prefs.begin(NVS_NAMESPACE, /*readOnly=*/true);
    bool migratedSlots[MODEL_COUNT_MAX] = {false};

    for (uint8_t index = 1; index <= MODEL_COUNT_MAX; index++) {
        ModelConfig model;
        bool loaded = false;

        // Slots beyond the catalog count do not exist yet. Do not send them
        // through the legacy/backup probing path: missing slots are common
        // after Delete Model and probing every historical format made both
        // startup and Model Select unnecessarily slow.
        if (storageReady && index <= modelCount) {
            char key[16];
            buildModelKey(index, key, sizeof(key));
            loaded = readModelBlobWithBackup(
                prefs,
                key,
                index,
                model,
                migratedSlots[index - 1]
            );
        }

        outModels[index - 1] = loaded
            ? model
            : ModelManager_createDefaultModel(index);
    }

    if (storageReady) {
        prefs.end();
    } else {
        DEBUG_PRINTLN("[MODEL] Cache load used defaults; NVS unavailable");
    }

    uint8_t seedIndex = clampModelIndex(
        ModelManager_getPersistedActiveModelIndex()
    );
    if (seedIndex > modelCount) seedIndex = modelCount;
    ensureRadioControlSettings(
        outModels[seedIndex - 1],
        migratedSlots[seedIndex - 1]
    );
    for (uint8_t index = 0; index < MODEL_COUNT_MAX; index++) {
        ModelManager_applyRadioControlSettings(outModels[index]);
    }

    for (uint8_t index = 1; index <= modelCount; index++) {
        if (migratedSlots[index - 1]) {
            ModelManager_saveModelToStorage(index, outModels[index - 1]);
        }
    }
}

bool ModelManager_saveModelToStorage(uint8_t index, const ModelConfig &model) {
    index = clampModelIndex(index);
    ModelConfig normalized = model;
    ensureRadioControlSettings(normalized);
    ModelManager_applyRadioControlSettings(normalized);
    ThrottleCurveUtils_sanitizePower(normalized.throttleCurve);

    char key[16];
    buildModelKey(index, key, sizeof(key));

    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, /*readOnly=*/false)) {
        DEBUG_PRINTLN("[MODEL] Preferences.begin (write) failed");
        return false;
    }

    bool ok = writeBlob(prefs, key, normalized, MODEL_STORAGE_VERSION);
    prefs.end();

    if (ok) {
        DEBUG_PRINTF("[MODEL] Saved model %u: %s\n", index, normalized.name);
    } else {
        DEBUG_PRINTF("[MODEL] Failed to save model %u\n", index);
    }

    return ok;
}

// ==========================================================
// ACTIVE INDEX PERSISTENCE
// ==========================================================

bool ModelManager_setActiveModelIndex(uint8_t index) {
    index = clampModelIndex(index);

    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, /*readOnly=*/false)) {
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
    if (!prefs.begin(NVS_NAMESPACE, /*readOnly=*/true)) {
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

// ==========================================================
// MODEL MANAGEMENT
// ==========================================================

uint8_t ModelManager_getModelCount() {
    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, /*readOnly=*/false)) return 1;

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

    // Before v1.14 all ten slots were shown permanently and there was no
    // collection record. Preserve every slot that actually exists rather than
    // guessing which user configurations are disposable.
    count = 0;
    for (uint8_t index = 1; index <= MODEL_COUNT_MAX; index++) {
        char key[16];
        char backupKey[17];
        buildModelKey(index, key, sizeof(key));
        buildBackupKey(key, backupKey, sizeof(backupKey));
        if (
            prefs.getBytesLength(key) != 0 ||
            prefs.getBytesLength(backupKey) != 0
        ) {
            count = index;
        }
    }
    if (count == 0) count = 1;

    const bool saved = writeBlob(
        prefs,
        NVS_KEY_MODEL_CATALOG,
        count,
        MODEL_CATALOG_STORAGE_VERSION
    );
    prefs.end();
    DEBUG_PRINTF(
        "[MODEL] Catalog migrated with %u model(s)%s\n",
        count,
        saved ? "" : " (RAM fallback)"
    );
    return count;
}

bool ModelManager_saveModelCount(uint8_t count) {
    if (count < 1 || count > MODEL_COUNT_MAX) return false;
    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, /*readOnly=*/false)) return false;
    const bool ok = writeBlob(
        prefs,
        NVS_KEY_MODEL_CATALOG,
        count,
        MODEL_CATALOG_STORAGE_VERSION
    );
    prefs.end();
    return ok;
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
    DEBUG_PRINTF("[MODEL] Added model %u\n", newIndex);
    return true;
}

bool ModelManager_deleteModel(
    uint8_t index,
    uint8_t &outActiveIndex
) {
    const uint8_t count = ModelManager_getModelCount();
    if (count <= 1 || index < 1 || index > count) return false;

    // Compact first while the old catalog remains valid. A failed write can
    // leave a duplicate slot, but never makes an existing model unreachable.
    for (uint8_t destination = index; destination < count; destination++) {
        const uint8_t sourceIndex = destination + 1;
        ModelConfig shifted;
        ModelManager_loadModelFromStorage(sourceIndex, shifted);

        char sourceDefault[sizeof(shifted.name)];
        snprintf(
            sourceDefault,
            sizeof(sourceDefault),
            "MODEL %02u",
            sourceIndex
        );
        if (strncmp(shifted.name, sourceDefault, sizeof(shifted.name)) == 0) {
            snprintf(
                shifted.name,
                sizeof(shifted.name),
                "MODEL %02u",
                destination
            );
        }
        if (!ModelManager_saveModelToStorage(destination, shifted)) {
            return false;
        }
    }

    uint8_t active = ModelManager_getPersistedActiveModelIndex();
    const uint8_t newCount = count - 1;
    if (active > index) active--;
    else if (active == index) active = index <= newCount ? index : newCount;
    if (!ModelManager_setActiveModelIndex(active)) return false;
    if (!ModelManager_saveModelCount(newCount)) return false;

    if (!removeModelStorageSlot(count)) {
        // The catalog is authoritative. A stale final slot is inaccessible
        // and will be overwritten by the next New Model operation.
        DEBUG_PRINTF("[MODEL] Deleted model %u; stale tail cleanup failed\n", index);
    }
    outActiveIndex = active;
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
    // Read whatever is actually in srcIndex; if it's corrupt this
    // will already have self-healed it to a default and returned
    // false, but `source` is still a valid model either way.
    ModelManager_loadModelFromStorage(srcIndex, source);

    bool ok = ModelManager_saveModelToStorage(dstIndex, source);

    if (ok) {
        DEBUG_PRINTF("[MODEL] Copied model %u -> %u\n", srcIndex, dstIndex);
    }

    return ok;
}

bool ModelManager_resetModel(uint8_t index) {
    index = clampModelIndex(index);

    ModelConfig defaultModel = ModelManager_createDefaultModel(index);
    bool ok = ModelManager_saveModelToStorage(index, defaultModel);

    if (ok) {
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

    // Safe copy: always leaves a null terminator, silently
    // truncates rather than overflowing if the caller passed
    // something longer than ModelConfig::name can hold.
    strncpy(model.name, newName, sizeof(model.name) - 1);
    model.name[sizeof(model.name) - 1] = '\0';

    bool ok = ModelManager_saveModelToStorage(index, model);

    if (ok) {
        DEBUG_PRINTF("[MODEL] Renamed model %u to '%s'\n", index, model.name);
    }

    return ok;
}

// ==========================================================
// GLOBAL TRANSMITTER SETTINGS
// ==========================================================

bool ModelManager_loadTransmitterSettings(TransmitterSettings &out) {
    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, /*readOnly=*/true)) {
        DEBUG_PRINTLN("[MODEL] Preferences.begin (read) failed for tx settings, using default");
        out = ModelManager_createDefaultTransmitterSettings();
        return false;
    }

    TransmitterSettings loaded;
    bool migrated = false;
    // A size mismatch may simply be the previous TransmitterSettings schema;
    // let the legacy attempt below decide before recording a validation fault.
    bool ok = readBlob(
        prefs,
        NVS_KEY_TX_SETTINGS,
        loaded,
        TRANSMITTER_SETTINGS_STORAGE_VERSION,
        false
    );
    if (!ok) {
        TransmitterSettingsV6 legacy;
        if (readBlob(prefs, NVS_KEY_TX_SETTINGS, legacy, 6)) {
            loaded = ModelManager_createDefaultTransmitterSettings();
            loaded.activeModelIndex = legacy.activeModelIndex;
            loaded.batteryType = legacy.batteryType;
            loaded.batteryWarningsEnabled = legacy.batteryWarningsEnabled;
            loaded.batteryLowMvPerCell = legacy.batteryLowMvPerCell;
            loaded.batteryCriticalMvPerCell = legacy.batteryCriticalMvPerCell;
            loaded.displayBrightnessPercent = legacy.displayBrightnessPercent;
            loaded.displayTimeoutMinutes = legacy.displayTimeoutMinutes;
            ok = true;
            migrated = true;
        }
    }
    prefs.end();

    if (!ok) {
        DEBUG_PRINTLN("[MODEL] Tx settings missing/corrupt, using default");
        out = ModelManager_createDefaultTransmitterSettings();

        // Self-heal, same rationale as model slots.
        ModelManager_saveTransmitterSettings(out);
        return false;
    }

    migrated = sanitizeTransmitterSettings(loaded) || migrated;
    out = loaded;
    if (migrated) {
        DEBUG_PRINTLN("[MODEL] Migrated transmitter settings");
        ModelManager_saveTransmitterSettings(out);
    }
    return true;
}

bool ModelManager_saveTransmitterSettings(const TransmitterSettings &settings) {
    TransmitterSettings sanitized = settings;
    sanitizeTransmitterSettings(sanitized);
    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, /*readOnly=*/false)) {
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
    if (!prefs.begin(NVS_NAMESPACE, /*readOnly=*/true)) {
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
    if (!prefs.begin(NVS_NAMESPACE, /*readOnly=*/false)) return false;
    if (prefs.getUChar(NVS_KEY_UI_ACCENT, 0xFF) == (uint8_t)color) {
        prefs.end();
        return true;
    }
    const size_t written = prefs.putUChar(NVS_KEY_UI_ACCENT, (uint8_t)color);
    prefs.end();
    return written == sizeof(uint8_t);
}

// ==========================================================
// FACTORY RESET
// ==========================================================

bool ModelManager_factoryReset() {
    DEBUG_PRINTLN("[MODEL] Factory reset requested");

    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, /*readOnly=*/false)) {
        DEBUG_PRINTLN("[MODEL] Preferences.begin (write) failed during factory reset");
        return false;
    }

    bool clearedOk = prefs.clear();
    prefs.end();

    if (!clearedOk) {
        DEBUG_PRINTLN("[MODEL] Preferences.clear() failed during factory reset");
        return false;
    }

    bool allOk = true;

    radioControlSettings = RadioControlSettingsStore_defaults();
    radioControlSettingsReady = true;
    if (!RadioControlSettingsStore_save(radioControlSettings)) {
        allOk = false;
    }
    SharedState_setRadioControlSettings(radioControlSettings);
    InputManager_configureRadioInputs(radioControlSettings);

    ModelConfig defaultModel = ModelManager_createDefaultModel(1);
    if (!ModelManager_saveModelToStorage(1, defaultModel)) {
        allOk = false;
    }
    if (!ModelManager_saveModelCount(1)) {
        allOk = false;
    }

    if (!ModelManager_setActiveModelIndex(1)) {
        allOk = false;
    }

    TransmitterSettings defaultSettings = ModelManager_createDefaultTransmitterSettings();
    if (!ModelManager_saveTransmitterSettings(defaultSettings)) {
        allOk = false;
    }

    if (allOk) {
        DEBUG_PRINTLN("[MODEL] Factory reset complete");
    } else {
        DEBUG_PRINTLN("[MODEL] Factory reset completed with errors");
    }

    return allOk;
}

// ==========================================================
// LIFECYCLE (existing signatures, now backed by real storage)
// ==========================================================

void ModelManager_begin() {
    // Determine which model should load on boot. This reads the
    // persisted active index (defaulting to 1 if nothing was ever
    // saved), then loads that model -- from NVS if present and
    // valid, otherwise from compiled-in defaults (which
    // ModelManager_loadModel/ModelManager_loadModelFromStorage
    // will also self-heal back into NVS).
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
    activeModelStorageHealthy =
        ModelManager_loadModelFromStorage(index, model);

    bool ok = SharedState_setActiveModel(model, index);

    if (ok) {
        DEBUG_PRINTF("[MODEL] Loaded model %u: %s\n", index, model.name);

        // Remember this as the model to auto-load next boot. This
        // is a small, infrequent write (only happens when the user
        // actually switches models), so it is not a flash-wear
        // concern in normal use.
        ModelManager_setActiveModelIndex(index);
    } else {
        DEBUG_PRINTLN("[MODEL] Failed to load model into SharedState");
    }

    return ok;
}

bool ModelManager_isActiveModelStorageHealthy() {
    return activeModelStorageHealthy;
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
