#include "DisplayOrientation.h"

#include <Preferences.h>

#include "SourceTxStorage.h"
#include "StorageHealth.h"

namespace {

constexpr uint32_t MAGIC = 0x53544F52UL;
constexpr uint8_t VERSION = 1;
constexpr char NAMESPACE[] = "rctx";
constexpr char PRIMARY_KEY[] = "displayRot";
constexpr char BACKUP_KEY[] = "displayRotB";

struct StoredOrientation {
    uint32_t magic;
    uint8_t version;
    uint8_t orientation;
    uint16_t reserved;
    uint32_t checksum;
};

DisplayOrientation runtimeOrientation = DISPLAY_ORIENTATION_DEFAULT;
DisplayOrientation confirmedOrientation = DISPLAY_ORIENTATION_DEFAULT;

uint32_t checksum(const StoredOrientation &stored) {
    uint32_t value = 2166136261UL;
    const uint8_t values[] = {
        stored.version,
        stored.orientation,
        (uint8_t)(stored.reserved & 0xFFU),
        (uint8_t)(stored.reserved >> 8)
    };
    for (uint8_t byte : values) {
        value ^= byte;
        value *= 16777619UL;
    }
    return value;
}

bool valid(const StoredOrientation &stored) {
    return stored.magic == MAGIC && stored.version == VERSION &&
        stored.orientation < DISPLAY_ORIENTATION_COUNT &&
        stored.reserved == 0 && stored.checksum == checksum(stored);
}

StoredOrientation makeStored(DisplayOrientation orientation) {
    StoredOrientation stored = {};
    stored.magic = MAGIC;
    stored.version = VERSION;
    stored.orientation = (uint8_t)orientation;
    stored.checksum = checksum(stored);
    return stored;
}

bool readKey(
    Preferences &preferences,
    const char *key,
    DisplayOrientation &orientation
) {
    if (preferences.getBytesLength(key) != sizeof(StoredOrientation)) {
        return false;
    }
    StoredOrientation stored = {};
    if (preferences.getBytes(key, &stored, sizeof(stored)) != sizeof(stored) ||
        !valid(stored)) return false;
    orientation = (DisplayOrientation)stored.orientation;
    return true;
}

}

bool DisplayOrientation_begin() {
    DisplayOrientation loaded = DISPLAY_ORIENTATION_DEFAULT;
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(preferences, NAMESPACE, true)) {
        runtimeOrientation = confirmedOrientation = DISPLAY_ORIENTATION_DEFAULT;
        return false;
    }
    const bool primary = readKey(preferences, PRIMARY_KEY, loaded);
    const bool backup = !primary && readKey(preferences, BACKUP_KEY, loaded);
    preferences.end();
    if (primary) StorageHealth_noteRead();
    if (backup) StorageHealth_noteRecovery();
    runtimeOrientation = confirmedOrientation = loaded;
    return primary || backup;
}

DisplayOrientation DisplayOrientation_current() {
    return runtimeOrientation;
}

DisplayOrientation DisplayOrientation_confirmed() {
    return confirmedOrientation;
}

void DisplayOrientation_applyRuntime(DisplayOrientation orientation) {
    runtimeOrientation = orientation < DISPLAY_ORIENTATION_COUNT
        ? orientation : DISPLAY_ORIENTATION_DEFAULT;
}

bool DisplayOrientation_saveConfirmed(DisplayOrientation orientation) {
    if (orientation >= DISPLAY_ORIENTATION_COUNT) return false;
    const StoredOrientation stored = makeStored(orientation);
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(preferences, NAMESPACE, false)) {
        StorageHealth_noteWriteFailure();
        return false;
    }
    StoredOrientation previous = {};
    const bool havePrevious =
        preferences.getBytesLength(PRIMARY_KEY) == sizeof(previous) &&
        preferences.getBytes(PRIMARY_KEY, &previous, sizeof(previous)) ==
            sizeof(previous) && valid(previous);
    const StoredOrientation recovery = havePrevious
        ? previous : makeStored(confirmedOrientation);
    bool okay = preferences.putBytes(
        BACKUP_KEY, &recovery, sizeof(recovery)) == sizeof(recovery);
    okay = okay && preferences.putBytes(
        PRIMARY_KEY, &stored, sizeof(stored)) == sizeof(stored);
    StoredOrientation verify = {};
    okay = okay && preferences.getBytes(
        PRIMARY_KEY, &verify, sizeof(verify)) == sizeof(verify) &&
        valid(verify) && verify.orientation == stored.orientation;
    preferences.end();
    if (!okay) {
        StorageHealth_noteWriteFailure();
        return false;
    }
    StorageHealth_noteWrite();
    runtimeOrientation = confirmedOrientation = orientation;
    return true;
}

const char *DisplayOrientation_label(DisplayOrientation orientation) {
    switch (orientation) {
        case DISPLAY_ORIENTATION_PORTRAIT_RIGHT: return "PORTRAIT";
        case DISPLAY_ORIENTATION_LANDSCAPE_FLIPPED:
            return "LANDSCAPE FLIPPED";
        case DISPLAY_ORIENTATION_PORTRAIT_LEFT:
            return "PORTRAIT FLIPPED";
        case DISPLAY_ORIENTATION_LANDSCAPE:
            return "LANDSCAPE";
        default: return "LANDSCAPE";
    }
}
