#ifndef SETTINGS_RECORD_STORE_H
#define SETTINGS_RECORD_STORE_H

#include <Preferences.h>
#include <stdint.h>
#include <string.h>

#include "SourceTxStorage.h"

uint32_t SettingsRecordStore_checksum(const void *bytes, size_t size);

template <typename Payload>
struct SettingsRecord {
    uint32_t magic;
    uint8_t version;
    Payload payload;
    uint32_t checksum;
};

template <typename Payload>
bool SettingsRecordStore_load(
    const char *nameSpace,
    const char *key,
    uint32_t magic,
    uint8_t version,
    Payload &out
) {
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, nameSpace, true)) return false;
    SettingsRecord<Payload> record = {};
    const bool loaded = preferences.isKey(key) &&
        preferences.getBytesLength(key) == sizeof(record) &&
        preferences.getBytes(key, &record, sizeof(record)) == sizeof(record) &&
        record.magic == magic && record.version == version &&
        record.checksum == SettingsRecordStore_checksum(
            &record.payload, sizeof(record.payload));
    preferences.end();
    if (!loaded) return false;
    out = record.payload;
    return true;
}

template <typename Payload>
bool SettingsRecordStore_save(
    const char *nameSpace,
    const char *key,
    uint32_t magic,
    uint8_t version,
    const Payload &payload
) {
    SettingsRecord<Payload> record = {};
    record.magic = magic;
    record.version = version;
    record.payload = payload;
#if defined(__GNUC__)
    __builtin_clear_padding(&record.payload);
#endif
    record.checksum = SettingsRecordStore_checksum(
        &record.payload, sizeof(record.payload));

    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, nameSpace, false)) return false;
    SettingsRecord<Payload> previous = {};
    const bool unchanged = preferences.isKey(key) &&
        preferences.getBytesLength(key) == sizeof(previous) &&
        preferences.getBytes(key, &previous, sizeof(previous)) ==
            sizeof(previous) &&
        previous.magic == magic && previous.version == version &&
        previous.checksum == SettingsRecordStore_checksum(
            &previous.payload, sizeof(previous.payload)) &&
        memcmp(&previous.payload, &record.payload, sizeof(record.payload)) == 0;
    const bool saved = unchanged ||
        preferences.putBytes(key, &record, sizeof(record)) == sizeof(record);
    preferences.end();
    return saved;
}

#endif
