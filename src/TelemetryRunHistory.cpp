#include "TelemetryRunHistory.h"

#include <Preferences.h>

#include "Debug.h"
#include "SourceTxStorage.h"
#include "StorageHealth.h"
#include "TelemetrySessionLogger.h"

namespace {

constexpr uint32_t HISTORY_MAGIC = 0x53545248UL;
constexpr uint8_t HISTORY_VERSION = 1;
constexpr char HISTORY_NAMESPACE[] = "txrunhist";
constexpr char HISTORY_KEY[] = "runs";

struct HistoryPayload {
    uint8_t count = 0;
    uint8_t writeIndex = 0;
    TelemetryRunRecord records[TELEMETRY_RUN_HISTORY_CAPACITY];
};

struct StoredHistory {
    uint32_t magic = HISTORY_MAGIC;
    uint8_t version = HISTORY_VERSION;
    HistoryPayload payload;
    uint32_t checksum = 0;
};

HistoryPayload history;
bool initialized = false;

uint32_t checksum(const HistoryPayload &payload) {
    const uint8_t *bytes = reinterpret_cast<const uint8_t *>(&payload);
    uint32_t value = 2166136261UL;
    for (size_t index = 0; index < sizeof(payload); index++) {
        value ^= bytes[index];
        value *= 16777619UL;
    }
    return value;
}

bool valid(const StoredHistory &stored) {
    return stored.magic == HISTORY_MAGIC &&
        stored.version == HISTORY_VERSION &&
        stored.payload.count <= TELEMETRY_RUN_HISTORY_CAPACITY &&
        stored.payload.writeIndex < TELEMETRY_RUN_HISTORY_CAPACITY &&
        stored.checksum == checksum(stored.payload);
}

bool save() {
    StoredHistory stored = {};
    stored.payload = history;
    stored.checksum = checksum(stored.payload);

    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, HISTORY_NAMESPACE, false)) {
        StorageHealth_noteWriteFailure();
        return false;
    }
    const bool written = preferences.putBytes(
        HISTORY_KEY, &stored, sizeof(stored)) == sizeof(stored);
    StoredHistory verify = {};
    const bool verified = written &&
        preferences.getBytesLength(HISTORY_KEY) == sizeof(verify) &&
        preferences.getBytes(HISTORY_KEY, &verify, sizeof(verify)) ==
            sizeof(verify) &&
        valid(verify) &&
        verify.checksum == stored.checksum;
    preferences.end();
    if (verified) StorageHealth_noteWrite();
    else StorageHealth_noteWriteFailure();
    return verified;
}

}  // namespace

void TelemetryRunHistory_begin() {
    if (initialized) return;
    initialized = true;
    history = HistoryPayload{};

    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, HISTORY_NAMESPACE, false)) {
        DEBUG_PRINTLN("[TELEMETRY] Run history unavailable; starting empty");
        return;
    }
    StoredHistory stored = {};
    const bool loaded = preferences.isKey(HISTORY_KEY) &&
        preferences.getBytesLength(HISTORY_KEY) == sizeof(stored) &&
        preferences.getBytes(HISTORY_KEY, &stored, sizeof(stored)) ==
            sizeof(stored);
    preferences.end();
    if (loaded && valid(stored)) {
        history = stored.payload;
        StorageHealth_noteRead();
    } else if (loaded) {
        StorageHealth_noteValidationFailure();
    }
    DEBUG_PRINTF(
        "[SYSTEM] Telemetry run history ready: %u/%u records\n",
        history.count,
        TELEMETRY_RUN_HISTORY_CAPACITY
    );
}

uint8_t TelemetryRunHistory_count() {
    if (!initialized) TelemetryRunHistory_begin();
    return history.count;
}

bool TelemetryRunHistory_get(
    uint8_t newestFirstIndex,
    TelemetryRunRecord &out
) {
    if (!initialized) TelemetryRunHistory_begin();
    if (newestFirstIndex >= history.count) return false;
    const uint8_t slot = (uint8_t)(
        (history.writeIndex + TELEMETRY_RUN_HISTORY_CAPACITY - 1U -
            newestFirstIndex) %
        TELEMETRY_RUN_HISTORY_CAPACITY
    );
    out = history.records[slot];
    return true;
}

uint16_t TelemetryRunHistory_maximumSpeedDeciKph() {
    if (!initialized) TelemetryRunHistory_begin();
    uint16_t maximum = 0;
    for (uint8_t index = 0; index < history.count; index++) {
        if (history.records[index].maximumSpeedDeciKph > maximum) {
            maximum = history.records[index].maximumSpeedDeciKph;
        }
    }
    return maximum;
}

bool TelemetryRunHistory_archive(const TelemetrySessionSnapshot &session) {
    if (!initialized) TelemetryRunHistory_begin();
    if (
        session.sampleCount == 0 &&
        session.durationSeconds == 0 &&
        session.maximumSpeedDeciKph == 0
    ) return false;

    const HistoryPayload previous = history;
    TelemetryRunRecord &record = history.records[history.writeIndex];
    record = TelemetryRunRecord{};
    record.dateTime = DashboardClock_settings();
    record.durationSeconds = session.durationSeconds;
    record.minimumRssi = session.minimumRssi;
    record.minimumLinkQuality = session.minimumLinkQuality;
    record.maximumSpeedDeciKph = session.maximumSpeedDeciKph;
    record.distanceM = session.distanceM;
    record.zeroTo50Ms = session.zeroTo50Ms;
    record.zeroTo100Ms = session.zeroTo100Ms;

    history.writeIndex = (uint8_t)(
        (history.writeIndex + 1U) % TELEMETRY_RUN_HISTORY_CAPACITY);
    if (history.count < TELEMETRY_RUN_HISTORY_CAPACITY) history.count++;
    if (save()) return true;
    history = previous;
    return false;
}

bool TelemetryRunHistory_clear() {
    if (!initialized) TelemetryRunHistory_begin();
    const HistoryPayload previous = history;
    history = HistoryPayload{};

    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, HISTORY_NAMESPACE, false)) {
        history = previous;
        StorageHealth_noteWriteFailure();
        return false;
    }
    const bool cleared = preferences.clear();
    const bool verified = cleared && !preferences.isKey(HISTORY_KEY);
    preferences.end();
    if (verified) {
        StorageHealth_noteWrite();
        return true;
    }
    history = previous;
    StorageHealth_noteWriteFailure();
    return false;
}
