#include "ReceiverFailsafeVerificationStore.h"

#include <Preferences.h>
#include <stdio.h>
#include <string.h>

#include "Config.h"
#include "SourceTxStorage.h"
#include "StorageHealth.h"

namespace {

constexpr uint32_t RECORD_MAGIC = 0x53544656UL;  // STFV
constexpr uint8_t RECORD_VERSION = 1;

struct VerificationRecord {
    uint32_t magic = RECORD_MAGIC;
    uint8_t version = RECORD_VERSION;
    uint8_t modelIndex = 0;
    uint8_t identityType = RECEIVER_FAILSAFE_ID_NONE;
    uint8_t modelMatchId = 255;
    uint32_t serialNumber = 0;
    uint32_t hardwareId = 0;
    uint32_t configurationHash = 0;
    uint32_t checksum = 0;
};

uint32_t checksum(const VerificationRecord &record) {
    VerificationRecord copy = record;
    copy.checksum = 0;
    const uint8_t *bytes = reinterpret_cast<const uint8_t *>(&copy);
    uint32_t hash = 2166136261UL;
    for (size_t index = 0; index < sizeof(copy); index++) {
        hash ^= bytes[index];
        hash *= 16777619UL;
    }
    return hash;
}

bool validIdentity(const ReceiverFailsafeIdentity &identity) {
    if (identity.type == RECEIVER_FAILSAFE_ID_SERIAL) {
        // 0x454C5253 is the generic ASCII "ELRS" family marker, not a
        // physical serial number.
        return identity.serialNumber != 0 &&
            identity.serialNumber != 0x454C5253UL;
    }
    return identity.type == RECEIVER_FAILSAFE_ID_MODEL_MATCH &&
        identity.modelMatchId <= 63;
}

void makeKey(uint8_t modelIndex, bool backup, char out[12]) {
    snprintf(out, 12, backup ? "fsb%02u" : "fsv%02u", modelIndex);
}

bool validRecord(const VerificationRecord &record, uint8_t modelIndex) {
    return record.magic == RECORD_MAGIC &&
        record.version == RECORD_VERSION &&
        record.modelIndex == modelIndex &&
        record.checksum == checksum(record);
}

bool identityMatches(
    const VerificationRecord &record,
    const ReceiverFailsafeIdentity &identity
) {
    if (record.identityType != identity.type) return false;
    if (identity.type == RECEIVER_FAILSAFE_ID_SERIAL) {
        return record.serialNumber == identity.serialNumber &&
            (record.hardwareId == 0 || identity.hardwareId == 0 ||
             record.hardwareId == identity.hardwareId);
    }
    return identity.type == RECEIVER_FAILSAFE_ID_MODEL_MATCH &&
        record.modelMatchId == identity.modelMatchId;
}

bool readAt(
    Preferences &preferences,
    const char *key,
    uint8_t modelIndex,
    VerificationRecord &record
) {
    return preferences.getBytesLength(key) == sizeof(record) &&
        preferences.getBytes(key, &record, sizeof(record)) == sizeof(record) &&
        validRecord(record, modelIndex);
}

}  // namespace

uint32_t ReceiverFailsafeVerificationStore_configHash(
    const FailsafeConfig &failsafe
) {
    uint32_t hash = 2166136261UL;
    const auto add = [&hash](uint8_t value) {
        hash ^= value;
        hash *= 16777619UL;
    };
    // Hash fields, not compiler-dependent struct padding.
    add((uint8_t)failsafe.mode);
    for (uint8_t channel = 0; channel < CRSF_CHANNEL_COUNT; channel++) {
        add((uint8_t)failsafe.channelPercent[channel]);
    }
    return hash == 0 ? 1U : hash;
}

bool ReceiverFailsafeVerificationStore_save(
    uint8_t modelIndex,
    const ReceiverFailsafeIdentity &identity,
    uint32_t configurationHash
) {
    if (modelIndex < 1 || modelIndex > MODEL_COUNT_MAX ||
        !validIdentity(identity) || configurationHash == 0) return false;

    VerificationRecord record;
    record.modelIndex = modelIndex;
    record.identityType = identity.type;
    record.modelMatchId = identity.modelMatchId;
    record.serialNumber = identity.serialNumber;
    record.hardwareId = identity.hardwareId;
    record.configurationHash = configurationHash;
    record.checksum = checksum(record);

    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences,
            "failsafe_vfy",
            false
        )) {
        StorageHealth_noteWriteFailure();
        return false;
    }
    char key[12];
    char backupKey[12];
    makeKey(modelIndex, false, key);
    makeKey(modelIndex, true, backupKey);

    VerificationRecord previous;
    const bool previousValid = readAt(
        preferences,
        key,
        modelIndex,
        previous
    );
    const VerificationRecord &backup = previousValid ? previous : record;
    bool ok = preferences.putBytes(backupKey, &backup, sizeof(backup)) ==
        sizeof(backup);
    ok = ok && preferences.putBytes(key, &record, sizeof(record)) ==
        sizeof(record);
    VerificationRecord verify;
    ok = ok && readAt(preferences, key, modelIndex, verify) &&
        identityMatches(verify, identity) &&
        verify.configurationHash == configurationHash;
    preferences.end();
    if (ok) StorageHealth_noteWrite();
    else StorageHealth_noteWriteFailure();
    return ok;
}

bool ReceiverFailsafeVerificationStore_matches(
    uint8_t modelIndex,
    const ReceiverFailsafeIdentity &identity,
    uint32_t configurationHash
) {
    if (modelIndex < 1 || modelIndex > MODEL_COUNT_MAX ||
        !validIdentity(identity) || configurationHash == 0) return false;
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences,
            "failsafe_vfy",
            true
        )) return false;
    char key[12];
    char backupKey[12];
    makeKey(modelIndex, false, key);
    makeKey(modelIndex, true, backupKey);
    VerificationRecord record;
    bool ok = readAt(preferences, key, modelIndex, record);
    if (!ok) {
        ok = readAt(preferences, backupKey, modelIndex, record);
        if (ok) StorageHealth_noteRecovery();
    }
    preferences.end();
    if (!ok) return false;
    StorageHealth_noteRead();
    return identityMatches(record, identity) &&
        record.configurationHash == configurationHash;
}

bool ReceiverFailsafeVerificationStore_invalidate(uint8_t modelIndex) {
    if (modelIndex < 1 || modelIndex > MODEL_COUNT_MAX) return false;
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences,
            "failsafe_vfy",
            false
        )) {
        StorageHealth_noteWriteFailure();
        return false;
    }
    char key[12];
    char backupKey[12];
    makeKey(modelIndex, false, key);
    makeKey(modelIndex, true, backupKey);
    bool ok = true;
    if (preferences.isKey(key)) ok = preferences.remove(key) && ok;
    if (preferences.isKey(backupKey)) {
        ok = preferences.remove(backupKey) && ok;
    }
    preferences.end();
    if (ok) StorageHealth_noteWrite();
    else StorageHealth_noteWriteFailure();
    return ok;
}

bool ReceiverFailsafeVerificationStore_clear() {
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences,
            "failsafe_vfy",
            false
        )) {
        StorageHealth_noteWriteFailure();
        return false;
    }
    const bool ok = preferences.clear();
    preferences.end();
    if (ok) StorageHealth_noteWrite();
    else StorageHealth_noteWriteFailure();
    return ok;
}
