#include "SettingsRecordStore.h"

uint32_t SettingsRecordStore_checksum(const void *valueBytes, size_t size) {
    const uint8_t *bytes = static_cast<const uint8_t *>(valueBytes);
    uint32_t value = 0;
    for (size_t index = 0; index < size; index++) {
        value = value * 31U + bytes[index];
    }
    return value;
}
