#include "FirmwareUpdateJournal.h"

#include <Preferences.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

namespace {

constexpr char UPDATE_NAMESPACE[] = "stxUpdate";
constexpr char UPDATE_KEY[] = "pending";
constexpr uint32_t UPDATE_MAGIC = 0x53545550UL;
constexpr uint8_t UPDATE_RECORD_VERSION = 1;

struct StoredRecord {
    uint32_t magic = UPDATE_MAGIC;
    uint8_t version = UPDATE_RECORD_VERSION;
    uint8_t reserved[3] = {0, 0, 0};
    char fromVersion[16] = {0};
    char targetVersion[16] = {0};
    uint32_t checksum = 0;
};

uint32_t checksum(const StoredRecord &record) {
    const uint8_t *bytes = reinterpret_cast<const uint8_t *>(&record);
    uint32_t hash = 2166136261UL;
    for (size_t index = 0; index < offsetof(StoredRecord, checksum); index++) {
        hash ^= bytes[index];
        hash *= 16777619UL;
    }
    return hash;
}

bool valid(const StoredRecord &record) {
    return record.magic == UPDATE_MAGIC &&
        record.version == UPDATE_RECORD_VERSION &&
        record.fromVersion[0] != '\0' &&
        record.targetVersion[0] != '\0' &&
        record.fromVersion[sizeof(record.fromVersion) - 1] == '\0' &&
        record.targetVersion[sizeof(record.targetVersion) - 1] == '\0' &&
        record.checksum == checksum(record);
}

}  // namespace

bool FirmwareUpdateJournal_load(FirmwareUpdateJournalRecord &record) {
    StoredRecord stored;
    Preferences preferences;
    if (!preferences.begin(UPDATE_NAMESPACE, true)) return false;
    const bool loaded =
        preferences.getBytesLength(UPDATE_KEY) == sizeof(stored) &&
        preferences.getBytes(UPDATE_KEY, &stored, sizeof(stored)) ==
            sizeof(stored) &&
        valid(stored);
    preferences.end();
    if (!loaded) return false;
    snprintf(record.fromVersion, sizeof(record.fromVersion), "%s",
        stored.fromVersion);
    snprintf(record.targetVersion, sizeof(record.targetVersion), "%s",
        stored.targetVersion);
    return true;
}

bool FirmwareUpdateJournal_record(
    const char *fromVersion,
    const char *targetVersion
) {
    if (fromVersion == nullptr || fromVersion[0] == '\0' ||
        targetVersion == nullptr || targetVersion[0] == '\0') return false;
    StoredRecord record;
    snprintf(record.fromVersion, sizeof(record.fromVersion), "%s", fromVersion);
    snprintf(record.targetVersion, sizeof(record.targetVersion), "%s",
        targetVersion);
    record.checksum = checksum(record);
    Preferences preferences;
    if (!preferences.begin(UPDATE_NAMESPACE, false)) return false;
    const bool saved = preferences.putBytes(
        UPDATE_KEY, &record, sizeof(record)) == sizeof(record);
    preferences.end();
    return saved;
}

bool FirmwareUpdateJournal_clear() {
    Preferences preferences;
    if (!preferences.begin(UPDATE_NAMESPACE, false)) return false;
    const bool cleared = !preferences.isKey(UPDATE_KEY) ||
        preferences.remove(UPDATE_KEY);
    preferences.end();
    return cleared;
}
