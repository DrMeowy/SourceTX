#include "DashboardLayoutStore.h"

#include <Preferences.h>
#include <string.h>

#include "DashboardLayoutValidation.h"
#include "SettingsRecordStore.h"
#include "SourceTxStorage.h"
#include "StorageHealth.h"

namespace {

constexpr char NVS_NAMESPACE[] = "dashLayouts";
constexpr char PRIMARY_KEY[] = "layout";
constexpr char BACKUP_KEY[] = "backup";
constexpr uint32_t STORAGE_MAGIC = 0x44534831U;
constexpr uint8_t STORAGE_VERSION = 1;

using StoredLayout = SettingsRecord<DashboardLayoutSchema1>;

bool validRecord(const StoredLayout &record) {
    return record.magic == STORAGE_MAGIC &&
        record.version == STORAGE_VERSION &&
        record.checksum == SettingsRecordStore_checksum(
            &record.payload,
            sizeof(record.payload)
        );
}

bool readRecord(
    Preferences &preferences,
    const char *key,
    StoredLayout &record
) {
    return preferences.isKey(key) &&
        preferences.getBytesLength(key) == sizeof(record) &&
        preferences.getBytes(key, &record, sizeof(record)) == sizeof(record) &&
        validRecord(record);
}

StoredLayout makeRecord(const DashboardLayoutSchema1 &layout) {
    StoredLayout record = {};
    record.magic = STORAGE_MAGIC;
    record.version = STORAGE_VERSION;
    record.payload = layout;
#if defined(__GNUC__)
    __builtin_clear_padding(&record.payload);
#endif
    record.checksum = SettingsRecordStore_checksum(
        &record.payload,
        sizeof(record.payload)
    );
    return record;
}

}  // namespace

bool DashboardLayoutStore_load(
    DashboardLayoutSchema1 &layout
) {
    DashboardLayout_makeClassic(layout);

    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, NVS_NAMESPACE, true)) return false;

    StoredLayout record = {};
    const bool primaryPresent = preferences.isKey(PRIMARY_KEY);
    const bool backupPresent = preferences.isKey(BACKUP_KEY);
    bool recovered = false;
    bool loaded = readRecord(preferences, PRIMARY_KEY, record);
    if (!loaded) {
        loaded = readRecord(preferences, BACKUP_KEY, record);
        recovered = loaded;
    }
    preferences.end();

    if (!loaded) {
        if (primaryPresent || backupPresent) {
            StorageHealth_noteValidationFailure();
        }
        return false;
    }

    DashboardLayoutSchema1 candidate = record.payload;
    const DashboardLayoutValidationResult validation =
        DashboardLayout_validateAndRepair(candidate);
    if (validation == DASHBOARD_LAYOUT_UNSUPPORTED_SCHEMA) {
        StorageHealth_noteValidationFailure();
        return false;
    }

    layout = candidate;
    StorageHealth_noteRead();
    if (recovered) StorageHealth_noteRecovery();
    return true;
}

bool DashboardLayoutStore_save(
    const DashboardLayoutSchema1 &layout
) {
    DashboardLayoutSchema1 candidate = layout;
    if (DashboardLayout_validateAndRepair(candidate) ==
        DASHBOARD_LAYOUT_UNSUPPORTED_SCHEMA) return false;

    const StoredLayout next = makeRecord(candidate);
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, NVS_NAMESPACE, false)) {
        StorageHealth_noteWriteFailure();
        return false;
    }

    StoredLayout previous = {};
    const bool previousValid = readRecord(preferences, PRIMARY_KEY, previous);
    if (previousValid &&
        memcmp(&previous.payload, &next.payload, sizeof(next.payload)) == 0) {
        preferences.end();
        return true;
    }

    const StoredLayout &recovery = previousValid ? previous : next;
    bool okay = preferences.putBytes(
        BACKUP_KEY, &recovery, sizeof(recovery)) == sizeof(recovery);
    okay = okay && preferences.putBytes(
        PRIMARY_KEY, &next, sizeof(next)) == sizeof(next);
    StoredLayout verify = {};
    okay = okay && readRecord(preferences, PRIMARY_KEY, verify) &&
        memcmp(&verify.payload, &next.payload, sizeof(next.payload)) == 0;
    preferences.end();

    if (okay) StorageHealth_noteWrite();
    else StorageHealth_noteWriteFailure();
    return okay;
}

bool DashboardLayoutStore_clearAll() {
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, NVS_NAMESPACE, false)) return false;
    const bool okay = preferences.clear();
    preferences.end();
    return okay;
}
