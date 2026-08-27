#include "SourceTxWifiCredentials.h"

#include <Preferences.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace {

constexpr char NAMESPACE[] = "stxWifi";
constexpr char CREDENTIAL_KEY[] = "last";
constexpr uint32_t CREDENTIAL_MAGIC = 0x53545746UL;
constexpr uint8_t CREDENTIAL_VERSION = 1;

struct CredentialRecord {
    uint32_t magic = CREDENTIAL_MAGIC;
    uint8_t version = CREDENTIAL_VERSION;
    uint8_t reserved[3] = {0, 0, 0};
    char ssid[33] = {0};
    char password[64] = {0};
    uint32_t checksum = 0;
};

uint32_t checksum(const CredentialRecord &record) {
    const uint8_t *bytes = reinterpret_cast<const uint8_t *>(&record);
    uint32_t hash = 2166136261UL;
    for (size_t index = 0; index < offsetof(CredentialRecord, checksum); index++) {
        hash ^= bytes[index];
        hash *= 16777619UL;
    }
    return hash;
}

bool valid(const CredentialRecord &record) {
    return record.magic == CREDENTIAL_MAGIC &&
        record.version == CREDENTIAL_VERSION &&
        record.ssid[0] != '\0' &&
        record.ssid[sizeof(record.ssid) - 1] == '\0' &&
        record.password[sizeof(record.password) - 1] == '\0' &&
        record.checksum == checksum(record);
}

}  // namespace

bool SourceTxWifiCredentials_load(
    const char *ssid,
    char *password,
    size_t passwordSize
) {
    if (ssid == nullptr || password == nullptr || passwordSize == 0) {
        return false;
    }
    password[0] = '\0';
    Preferences preferences;
    if (!preferences.begin(NAMESPACE, false)) return false;
    CredentialRecord record;
    const bool loaded =
        preferences.isKey(CREDENTIAL_KEY) &&
        preferences.getBytesLength(CREDENTIAL_KEY) == sizeof(record) &&
        preferences.getBytes(CREDENTIAL_KEY, &record, sizeof(record)) ==
            sizeof(record) &&
        valid(record) && strcmp(record.ssid, ssid) == 0;
    preferences.end();
    if (!loaded) return false;
    snprintf(password, passwordSize, "%s", record.password);
    memset(&record, 0, sizeof(record));
    return true;
}

bool SourceTxWifiCredentials_save(const char *ssid, const char *password) {
    if (ssid == nullptr || ssid[0] == '\0' || password == nullptr) return false;
    CredentialRecord record;
    snprintf(record.ssid, sizeof(record.ssid), "%s", ssid);
    snprintf(record.password, sizeof(record.password), "%s", password);
    record.checksum = checksum(record);

    Preferences preferences;
    if (!preferences.begin(NAMESPACE, false)) {
        memset(&record, 0, sizeof(record));
        return false;
    }
    const bool saved =
        preferences.putBytes(CREDENTIAL_KEY, &record, sizeof(record)) ==
        sizeof(record);
    preferences.end();
    memset(&record, 0, sizeof(record));
    return saved;
}

bool SourceTxWifiCredentials_clear() {
    Preferences preferences;
    if (!preferences.begin(NAMESPACE, false)) return false;
    const bool cleared = !preferences.isKey(CREDENTIAL_KEY) ||
        preferences.remove(CREDENTIAL_KEY);
    preferences.end();
    return cleared;
}
