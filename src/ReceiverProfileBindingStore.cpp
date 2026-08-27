#include "ReceiverProfileBindingStore.h"

#include <Preferences.h>
#include <string.h>

#include "Debug.h"
#include "ModelManager.h"
#include "SourceTxStorage.h"
#include "StorageHealth.h"

namespace {

constexpr uint32_t STORAGE_MAGIC = 0x53525842UL;  // 'SRXB'
constexpr uint8_t STORAGE_VERSION = 2;
constexpr char STORAGE_NAMESPACE[] = "rxmatch";
constexpr char PRIMARY_KEY[] = "bindings";
constexpr char BACKUP_KEY[] = "bindingsBak";
constexpr char DELETE_MARKER_KEY[] = "bindDelTxn";
constexpr char DELETE_MARKER_BACKUP_KEY[] = "bindDelTxnB";
constexpr char DELETE_DONE_KEY[] = "bindDelDone";

struct BindingPayload {
    uint8_t count = 0;
    ReceiverModelBinding records[MODEL_COUNT_MAX];
};

struct StoredBindings {
    uint32_t magic = STORAGE_MAGIC;
    uint8_t version = STORAGE_VERSION;
    BindingPayload payload;
    uint32_t checksum = 0;
};

struct BindingDeleteMarker {
    uint32_t magic = 0x42445458UL;  // 'BDTX'
    uint8_t version = 1;
    uint32_t transactionId = 0;
    uint8_t deletedModelIndex = 0;
    uint32_t beforeChecksum = 0;
    uint32_t afterChecksum = 0;
};

BindingPayload bindings;
bool initialized = false;

uint32_t checksum(const BindingPayload &payload) {
    uint32_t value = 2166136261UL;
    const auto addByte = [&value](uint8_t byte) {
        value ^= byte;
        value *= 16777619UL;
    };
    addByte(payload.count);
    for (uint8_t index = 0; index < MODEL_COUNT_MAX; index++) {
        const ReceiverModelBinding &record = payload.records[index];
        addByte(record.identityType);
        for (uint8_t shift = 0; shift < 32; shift += 8) {
            addByte((uint8_t)(record.receiverSerial >> shift));
            addByte((uint8_t)(record.receiverHardwareId >> shift));
        }
        addByte(record.modelMatchId);
        addByte(record.modelIndex);
        addByte(record.enabled ? 1 : 0);
    }
    return value;
}

bool samePayload(const BindingPayload &left, const BindingPayload &right) {
    if (left.count != right.count) return false;
    for (uint8_t index = 0; index < left.count; index++) {
        const ReceiverModelBinding &a = left.records[index];
        const ReceiverModelBinding &b = right.records[index];
        if (
            a.identityType != b.identityType ||
            a.receiverSerial != b.receiverSerial ||
            a.receiverHardwareId != b.receiverHardwareId ||
            a.modelMatchId != b.modelMatchId ||
            a.modelIndex != b.modelIndex ||
            a.enabled != b.enabled
        ) return false;
    }
    return true;
}

bool valid(const StoredBindings &stored) {
    if (
        stored.magic != STORAGE_MAGIC ||
        stored.version != STORAGE_VERSION ||
        stored.payload.count > MODEL_COUNT_MAX ||
        stored.checksum != checksum(stored.payload)
    ) return false;

    const uint8_t modelCount = ModelManager_getModelCount();
    for (uint8_t index = 0; index < stored.payload.count; index++) {
        const ReceiverModelBinding &record = stored.payload.records[index];
        const bool serialIdentity =
            record.identityType == RECEIVER_BINDING_ID_SERIAL;
        const bool modelMatchIdentity =
            record.identityType == RECEIVER_BINDING_ID_MODEL_MATCH;
        if (!record.enabled || record.modelIndex < 1 ||
            record.modelIndex > modelCount ||
            (!serialIdentity && !modelMatchIdentity) ||
            (serialIdentity &&
             (record.receiverSerial == 0 ||
              record.modelMatchId != RECEIVER_MODEL_MATCH_DISABLED)) ||
            (modelMatchIdentity &&
             (record.receiverSerial != 0 ||
              record.receiverHardwareId != 0 ||
              record.modelMatchId == RECEIVER_MODEL_MATCH_DISABLED ||
              record.modelMatchId > RECEIVER_MODEL_MATCH_MAX_ID))) {
            return false;
        }
        for (uint8_t other = index + 1; other < stored.payload.count; other++) {
            const ReceiverModelBinding &candidate =
                stored.payload.records[other];
            if (!candidate.enabled) continue;
            if (candidate.modelIndex == record.modelIndex) return false;
            if (
                candidate.identityType == RECEIVER_BINDING_ID_SERIAL &&
                record.identityType == RECEIVER_BINDING_ID_SERIAL &&
                candidate.receiverSerial == record.receiverSerial
            ) return false;
            if (
                candidate.identityType == RECEIVER_BINDING_ID_MODEL_MATCH &&
                record.identityType == RECEIVER_BINDING_ID_MODEL_MATCH &&
                candidate.modelMatchId == record.modelMatchId
            ) return false;
        }
    }
    return true;
}

bool readStored(
    Preferences &preferences,
    const char *key,
    StoredBindings &out
) {
    return preferences.isKey(key) &&
        preferences.getBytesLength(key) == sizeof(out) &&
        preferences.getBytes(key, &out, sizeof(out)) == sizeof(out) &&
        valid(out);
}

bool savePayload(const BindingPayload &payload) {
    StoredBindings next;
    next.payload = payload;
    next.checksum = checksum(next.payload);

    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, STORAGE_NAMESPACE, false)) {
        StorageHealth_noteWriteFailure();
        return false;
    }

    StoredBindings current;
    const bool currentValid = readStored(preferences, PRIMARY_KEY, current);
    if (
        currentValid &&
        samePayload(current.payload, next.payload)
    ) {
        preferences.end();
        return true;
    }

    bool ok = true;
    if (currentValid) {
        ok = preferences.putBytes(BACKUP_KEY, &current, sizeof(current)) ==
            sizeof(current);
    }
    ok = ok && preferences.putBytes(PRIMARY_KEY, &next, sizeof(next)) ==
        sizeof(next);

    StoredBindings verify;
    ok = ok && readStored(preferences, PRIMARY_KEY, verify) &&
        verify.checksum == next.checksum;
    preferences.end();

    if (ok) StorageHealth_noteWrite();
    else StorageHealth_noteWriteFailure();
    return ok;
}

void ensureStarted() {
    if (!initialized) ReceiverProfileBindingStore_begin();
}

BindingPayload deleteModelFromPayload(
    const BindingPayload &source,
    uint8_t deletedModelIndex
) {
    BindingPayload next = {};
    for (uint8_t index = 0; index < source.count; index++) {
        ReceiverModelBinding record = source.records[index];
        if (record.modelIndex == deletedModelIndex) continue;
        if (record.modelIndex > deletedModelIndex) record.modelIndex--;
        next.records[next.count++] = record;
    }
    return next;
}

bool validDeleteMarker(const BindingDeleteMarker &marker) {
    return marker.magic == 0x42445458UL &&
        marker.version == 1 &&
        marker.transactionId != 0 &&
        marker.deletedModelIndex >= 1 &&
        marker.deletedModelIndex <= MODEL_COUNT_MAX;
}

bool readDeleteMarkerAt(
    Preferences &preferences,
    const char *key,
    BindingDeleteMarker &marker
) {
    return preferences.isKey(key) &&
        preferences.getBytesLength(key) == sizeof(marker) &&
        preferences.getBytes(key, &marker, sizeof(marker)) == sizeof(marker) &&
        validDeleteMarker(marker);
}

bool readDeleteState(
    uint32_t &doneTransaction,
    BindingDeleteMarker &marker,
    bool &markerValid
) {
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, STORAGE_NAMESPACE, false)) return false;
    doneTransaction = preferences.getUInt(DELETE_DONE_KEY, 0);
    markerValid = readDeleteMarkerAt(
        preferences,
        DELETE_MARKER_KEY,
        marker
    ) || readDeleteMarkerAt(
        preferences,
        DELETE_MARKER_BACKUP_KEY,
        marker
    );
    preferences.end();
    return true;
}

bool writeDeleteMarker(const BindingDeleteMarker &marker) {
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, STORAGE_NAMESPACE, false)) return false;
    BindingDeleteMarker previous = {};
    const bool havePrevious = readDeleteMarkerAt(
        preferences,
        DELETE_MARKER_KEY,
        previous
    );
    const BindingDeleteMarker &recovery = havePrevious ? previous : marker;
    bool ok = preferences.putBytes(
        DELETE_MARKER_BACKUP_KEY,
        &recovery,
        sizeof(recovery)
    ) == sizeof(recovery);
    ok = ok && preferences.putBytes(
        DELETE_MARKER_KEY,
        &marker,
        sizeof(marker)
    ) == sizeof(marker);
    BindingDeleteMarker verify = {};
    ok = ok && preferences.getBytes(
        DELETE_MARKER_KEY,
        &verify,
        sizeof(verify)
    ) == sizeof(verify) &&
        verify.magic == marker.magic &&
        verify.version == marker.version &&
        verify.transactionId == marker.transactionId &&
        verify.deletedModelIndex == marker.deletedModelIndex &&
        verify.beforeChecksum == marker.beforeChecksum &&
        verify.afterChecksum == marker.afterChecksum;
    preferences.end();
    return ok;
}

bool finishDeleteTransaction(uint32_t transactionId) {
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, STORAGE_NAMESPACE, false)) return false;
    bool ok = preferences.putUInt(DELETE_DONE_KEY, transactionId) ==
        sizeof(transactionId);
    ok = ok && preferences.getUInt(DELETE_DONE_KEY, 0) == transactionId;
    if (ok && preferences.isKey(DELETE_MARKER_KEY)) {
        ok = preferences.remove(DELETE_MARKER_KEY);
    }
    if (ok && preferences.isKey(DELETE_MARKER_BACKUP_KEY)) {
        ok = preferences.remove(DELETE_MARKER_BACKUP_KEY);
    }
    preferences.end();
    return ok;
}

}  // namespace

bool ReceiverProfileBindingStore_begin() {
    if (initialized) return true;
    initialized = true;
    bindings = BindingPayload();

    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, STORAGE_NAMESPACE, false)) {
        DEBUG_PRINTLN("[RXMATCH] Binding storage unavailable; using empty table");
        return false;
    }

    StoredBindings stored;
    bool loaded = readStored(preferences, PRIMARY_KEY, stored);
    bool recovered = false;
    const bool primaryPresent = preferences.isKey(PRIMARY_KEY);
    if (!loaded) {
        loaded = readStored(preferences, BACKUP_KEY, stored);
        recovered = loaded;
    }
    if (loaded) bindings = stored.payload;
    if (recovered) {
        const bool restored = preferences.putBytes(
            PRIMARY_KEY,
            &stored,
            sizeof(stored)
        ) == sizeof(stored);
        if (restored) StorageHealth_noteRecovery();
        else StorageHealth_noteWriteFailure();
    } else if (loaded) {
        StorageHealth_noteRead();
    } else if (primaryPresent || preferences.isKey(BACKUP_KEY)) {
        StorageHealth_noteValidationFailure();
    }
    preferences.end();

    DEBUG_PRINTF(
        "[SYSTEM] Receiver profile bindings ready: %u/%u%s\n",
        bindings.count,
        MODEL_COUNT_MAX,
        recovered ? " (recovered)" : ""
    );
    return loaded || !primaryPresent;
}

ReceiverBindingLookup ReceiverProfileBindingStore_findReceiver(
    uint32_t receiverSerial,
    uint32_t receiverHardwareId,
    ReceiverModelBinding &out
) {
    ensureStarted();
    out = ReceiverModelBinding();
    if (receiverSerial == 0) return RECEIVER_BINDING_NOT_FOUND;
    for (uint8_t index = 0; index < bindings.count; index++) {
        const ReceiverModelBinding &record = bindings.records[index];
        if (!record.enabled ||
            record.identityType != RECEIVER_BINDING_ID_SERIAL ||
            record.receiverSerial != receiverSerial) continue;
        out = record;
        if (
            record.receiverHardwareId != 0 && receiverHardwareId != 0 &&
            record.receiverHardwareId != receiverHardwareId
        ) return RECEIVER_BINDING_HARDWARE_CONFLICT;
        return RECEIVER_BINDING_FOUND;
    }
    return RECEIVER_BINDING_NOT_FOUND;
}

ReceiverBindingLookup ReceiverProfileBindingStore_findModelMatch(
    uint8_t modelMatchId,
    ReceiverModelBinding &out
) {
    ensureStarted();
    out = ReceiverModelBinding();
    if (modelMatchId == RECEIVER_MODEL_MATCH_DISABLED) {
        return RECEIVER_BINDING_NOT_FOUND;
    }
    for (uint8_t index = 0; index < bindings.count; index++) {
        const ReceiverModelBinding &record = bindings.records[index];
        if (!record.enabled ||
            record.identityType != RECEIVER_BINDING_ID_MODEL_MATCH ||
            record.modelMatchId != modelMatchId) continue;
        out = record;
        return RECEIVER_BINDING_FOUND;
    }
    return RECEIVER_BINDING_NOT_FOUND;
}

bool ReceiverProfileBindingStore_findModel(
    uint8_t modelIndex,
    ReceiverModelBinding &out
) {
    ensureStarted();
    out = ReceiverModelBinding();
    for (uint8_t index = 0; index < bindings.count; index++) {
        if (bindings.records[index].enabled &&
            bindings.records[index].modelIndex == modelIndex) {
            out = bindings.records[index];
            return true;
        }
    }
    return false;
}

bool ReceiverProfileBindingStore_assign(
    uint32_t receiverSerial,
    uint32_t receiverHardwareId,
    uint8_t modelIndex,
    bool replaceModelBinding
) {
    ensureStarted();
    const uint8_t modelCount = ModelManager_getModelCount();
    if (receiverSerial == 0 || modelIndex < 1 || modelIndex > modelCount) {
        return false;
    }

    BindingPayload next = bindings;
    int receiverSlot = -1;
    int modelSlot = -1;
    for (uint8_t index = 0; index < next.count; index++) {
        if (next.records[index].identityType == RECEIVER_BINDING_ID_SERIAL &&
            next.records[index].receiverSerial == receiverSerial) {
            receiverSlot = index;
        }
        if (next.records[index].modelIndex == modelIndex) modelSlot = index;
    }

    if (modelSlot >= 0 && modelSlot != receiverSlot && !replaceModelBinding) {
        return false;
    }

    // Remove the old model association after replacement is confirmed.
    // Compaction gives the stored payload a stable order.
    if (modelSlot >= 0 && modelSlot != receiverSlot) {
        for (uint8_t index = (uint8_t)modelSlot; index + 1 < next.count; index++) {
            next.records[index] = next.records[index + 1];
        }
        next.records[--next.count] = ReceiverModelBinding();
        if (receiverSlot > modelSlot) receiverSlot--;
    }

    ReceiverModelBinding record;
    record.identityType = RECEIVER_BINDING_ID_SERIAL;
    record.receiverSerial = receiverSerial;
    record.receiverHardwareId = receiverHardwareId;
    record.modelMatchId = RECEIVER_MODEL_MATCH_DISABLED;
    record.modelIndex = modelIndex;
    record.enabled = true;
    if (receiverSlot >= 0) {
        next.records[receiverSlot] = record;
    } else {
        if (next.count >= MODEL_COUNT_MAX) return false;
        next.records[next.count++] = record;
    }

    if (!savePayload(next)) return false;
    bindings = next;
    return true;
}

bool ReceiverProfileBindingStore_assignModelMatch(
    uint8_t modelMatchId,
    uint8_t modelIndex,
    bool replaceModelBinding
) {
    ensureStarted();
    const uint8_t modelCount = ModelManager_getModelCount();
    if (
        modelMatchId == RECEIVER_MODEL_MATCH_DISABLED ||
        modelMatchId > RECEIVER_MODEL_MATCH_MAX_ID ||
        modelIndex < 1 || modelIndex > modelCount
    ) return false;

    BindingPayload next = bindings;
    int idSlot = -1;
    int modelSlot = -1;
    for (uint8_t index = 0; index < next.count; index++) {
        const ReceiverModelBinding &record = next.records[index];
        if (
            record.identityType == RECEIVER_BINDING_ID_MODEL_MATCH &&
            record.modelMatchId == modelMatchId
        ) idSlot = index;
        if (record.modelIndex == modelIndex) modelSlot = index;
    }

    if (modelSlot >= 0 && modelSlot != idSlot && !replaceModelBinding) {
        return false;
    }
    if (modelSlot >= 0 && modelSlot != idSlot) {
        for (uint8_t index = (uint8_t)modelSlot;
             index + 1 < next.count; index++) {
            next.records[index] = next.records[index + 1];
        }
        next.records[--next.count] = ReceiverModelBinding();
        if (idSlot > modelSlot) idSlot--;
    }

    ReceiverModelBinding record;
    record.identityType = RECEIVER_BINDING_ID_MODEL_MATCH;
    record.receiverSerial = 0;
    record.receiverHardwareId = 0;
    record.modelMatchId = modelMatchId;
    record.modelIndex = modelIndex;
    record.enabled = true;
    if (idSlot >= 0) {
        next.records[idSlot] = record;
    } else {
        if (next.count >= MODEL_COUNT_MAX) return false;
        next.records[next.count++] = record;
    }

    if (!savePayload(next)) return false;
    bindings = next;
    return true;
}

bool ReceiverProfileBindingStore_nextModelMatchId(uint8_t &out) {
    ensureStarted();
    for (uint16_t candidate = 1;
         candidate <= RECEIVER_MODEL_MATCH_MAX_ID;
         candidate++) {
        bool used = false;
        for (uint8_t index = 0; index < bindings.count; index++) {
            const ReceiverModelBinding &record = bindings.records[index];
            if (
                record.enabled &&
                record.identityType == RECEIVER_BINDING_ID_MODEL_MATCH &&
                record.modelMatchId == candidate
            ) {
                used = true;
                break;
            }
        }
        if (!used) {
            out = (uint8_t)candidate;
            return true;
        }
    }
    out = RECEIVER_MODEL_MATCH_DISABLED;
    return false;
}

bool ReceiverProfileBindingStore_removeReceiver(uint32_t receiverSerial) {
    ensureStarted();
    BindingPayload next = bindings;
    for (uint8_t index = 0; index < next.count; index++) {
        if (next.records[index].identityType != RECEIVER_BINDING_ID_SERIAL ||
            next.records[index].receiverSerial != receiverSerial) continue;
        for (uint8_t move = index; move + 1 < next.count; move++) {
            next.records[move] = next.records[move + 1];
        }
        next.records[--next.count] = ReceiverModelBinding();
        if (!savePayload(next)) return false;
        bindings = next;
        return true;
    }
    return true;
}

bool ReceiverProfileBindingStore_onModelDeleted(uint8_t deletedModelIndex) {
    ensureStarted();
    const BindingPayload next = deleteModelFromPayload(
        bindings,
        deletedModelIndex
    );
    if (samePayload(next, bindings)) return true;
    if (!savePayload(next)) return false;
    bindings = next;
    return true;
}

bool ReceiverProfileBindingStore_onModelReplaced(uint8_t modelIndex) {
    ensureStarted();
    BindingPayload next = bindings;
    uint8_t write = 0;
    const uint8_t previousCount = next.count;
    for (uint8_t read = 0; read < previousCount; read++) {
        if (next.records[read].enabled &&
            next.records[read].modelIndex == modelIndex) continue;
        if (write != read) next.records[write] = next.records[read];
        write++;
    }
    next.count = write;
    while (write < MODEL_COUNT_MAX) {
        next.records[write++] = ReceiverModelBinding();
    }
    if (samePayload(next, bindings)) return true;
    if (!savePayload(next)) return false;
    bindings = next;
    return true;
}

bool ReceiverProfileBindingStore_applyModelDeletion(
    uint8_t deletedModelIndex,
    uint32_t transactionId
) {
    if (transactionId == 0) return false;
    ensureStarted();

    uint32_t completed = 0;
    BindingDeleteMarker marker = {};
    bool markerValid = false;
    if (!readDeleteState(completed, marker, markerValid)) return false;
    if (completed == transactionId) {
        return finishDeleteTransaction(transactionId);
    }

    if (markerValid) {
        if (marker.transactionId != transactionId ||
            marker.deletedModelIndex != deletedModelIndex) return false;
    } else {
        const BindingPayload next = deleteModelFromPayload(
            bindings,
            deletedModelIndex
        );
        marker.transactionId = transactionId;
        marker.deletedModelIndex = deletedModelIndex;
        marker.beforeChecksum = checksum(bindings);
        marker.afterChecksum = checksum(next);
        if (!writeDeleteMarker(marker)) return false;
    }

    const uint32_t currentChecksum = checksum(bindings);
    if (currentChecksum == marker.beforeChecksum) {
        const BindingPayload next = deleteModelFromPayload(
            bindings,
            deletedModelIndex
        );
        if (checksum(next) != marker.afterChecksum || !savePayload(next)) {
            return false;
        }
        bindings = next;
    } else if (currentChecksum != marker.afterChecksum) {
        return false;
    }

    return finishDeleteTransaction(transactionId);
}

bool ReceiverProfileBindingStore_clear() {
    ensureStarted();
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, STORAGE_NAMESPACE, false)) return false;
    const bool ok = preferences.clear();
    preferences.end();
    if (ok) {
        bindings = BindingPayload();
        StorageHealth_noteWrite();
    } else StorageHealth_noteWriteFailure();
    return ok;
}

uint8_t ReceiverProfileBindingStore_count() {
    ensureStarted();
    return bindings.count;
}
