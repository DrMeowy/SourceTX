#include "GpsLapTimer.h"

#include <Arduino.h>
#include <Preferences.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "Debug.h"
#include "GpsLapGateMath.h"
#include "SharedState.h"
#include "SourceTxStorage.h"
#include "StorageHealth.h"
#include "VoiceAudioController.h"

namespace {

constexpr uint32_t GATE_MAGIC = 0x53544754UL;
constexpr uint8_t GATE_VERSION = 1;
constexpr char GATE_NAMESPACE[] = "txlapgate";
constexpr float GATE_HALF_WIDTH_M = 15.0f;
constexpr float APPROACH_ARM_DISTANCE_M = 2.0f;
constexpr float MAX_REASONABLE_GATE_DISTANCE_M = 250.0f;
constexpr uint8_t MINIMUM_SATELLITES = 4;
constexpr uint16_t MINIMUM_GATE_SPEED_DECI_KPH = 30;  // 3 km/h
constexpr uint32_t MINIMUM_LAP_MS = 4000;
constexpr uint32_t MAX_GPS_GAP_MS = 2500;
constexpr uint32_t MODEL_POLL_MS = 500;
constexpr uint32_t DELETE_MAGIC = 0x47445458UL;  // 'GDTX'
constexpr uint8_t DELETE_VERSION = 1;
constexpr char DELETE_MARKER_KEY[] = "gateDelTxn";
constexpr char DELETE_MARKER_BACKUP_KEY[] = "gateDelTxnB";
constexpr char DELETE_DONE_KEY[] = "gateDelDone";

struct GatePayload {
    bool valid = false;
    int32_t latitudeDegE7 = 0;
    int32_t longitudeDegE7 = 0;
    uint16_t approachHeadingCentiDeg = 0;
};

struct StoredGate {
    uint32_t magic = GATE_MAGIC;
    uint8_t version = GATE_VERSION;
    GatePayload payload;
    uint32_t checksum = 0;
};

struct GateDeleteMarker {
    uint32_t magic = DELETE_MAGIC;
    uint8_t version = DELETE_VERSION;
    uint32_t transactionId = 0;
    uint8_t deletedIndex = 0;
    uint8_t previousCount = 0;
    uint8_t nextDestination = 0;
    bool tailRemoved = false;
};

GatePayload gate;
uint8_t activeModelIndex = 1;
uint32_t lastModelPollMs = 0;
uint32_t lastGpsTimestampMs = 0;
float previousAlongM = 0.0f;
bool previousPositionValid = false;
bool approachSideSeen = false;
bool timing = false;
uint32_t lapStartedMs = 0;
uint32_t lastLapMs = 0;
uint32_t bestLapMs = 0;
uint16_t lapCount = 0;
uint8_t satellites = 0;
uint16_t speedDeciKph = 0;
bool gpsReady = false;

uint32_t checksum(const GatePayload &payload) {
    const uint8_t *bytes = reinterpret_cast<const uint8_t *>(&payload);
    uint32_t value = 2166136261UL;
    for (size_t index = 0; index < sizeof(payload); index++) {
        value ^= bytes[index];
        value *= 16777619UL;
    }
    return value;
}

bool valid(const StoredGate &stored) {
    return stored.magic == GATE_MAGIC &&
        stored.version == GATE_VERSION &&
        stored.checksum == checksum(stored.payload) &&
        (!stored.payload.valid ||
            (stored.payload.latitudeDegE7 >= -900000000L &&
             stored.payload.latitudeDegE7 <= 900000000L &&
             stored.payload.longitudeDegE7 >= -1800000000L &&
             stored.payload.longitudeDegE7 <= 1800000000L &&
             stored.payload.approachHeadingCentiDeg < 36000U));
}

void buildKey(uint8_t modelIndex, bool backup, char *out, size_t outSize) {
    snprintf(out, outSize, backup ? "gateB%02u" : "gate%02u", modelIndex);
}

void resetRuntime() {
    lastGpsTimestampMs = 0;
    previousAlongM = 0.0f;
    previousPositionValid = false;
    approachSideSeen = false;
    timing = false;
    lapStartedMs = 0;
    lastLapMs = 0;
    bestLapMs = 0;
    lapCount = 0;
    satellites = 0;
    speedDeciKph = 0;
    gpsReady = false;
}

bool readGateAtKey(Preferences &preferences, const char *key, GatePayload &out) {
    StoredGate stored = {};
    if (!preferences.isKey(key) ||
        preferences.getBytesLength(key) != sizeof(stored) ||
        preferences.getBytes(key, &stored, sizeof(stored)) != sizeof(stored) ||
        !valid(stored)) {
        return false;
    }
    out = stored.payload;
    return true;
}

bool writeGateTransaction(
    Preferences &preferences,
    uint8_t modelIndex,
    const GatePayload &payload
) {
    char primaryKey[12];
    char backupKey[12];
    buildKey(modelIndex, false, primaryKey, sizeof(primaryKey));
    buildKey(modelIndex, true, backupKey, sizeof(backupKey));

    GatePayload current = {};
    const bool currentValid = readGateAtKey(
        preferences,
        primaryKey,
        current
    );
    if (currentValid && memcmp(&current, &payload, sizeof(payload)) == 0) {
        return true;
    }

    const GatePayload &recoveryPayload = currentValid ? current : payload;
    StoredGate recovery = {};
    recovery.payload = recoveryPayload;
    recovery.checksum = checksum(recovery.payload);
    if (preferences.putBytes(
            backupKey,
            &recovery,
            sizeof(recovery)
        ) != sizeof(recovery)) return false;

    StoredGate next = {};
    next.payload = payload;
    next.checksum = checksum(next.payload);
    if (preferences.putBytes(primaryKey, &next, sizeof(next)) != sizeof(next)) {
        return false;
    }
    GatePayload verified = {};
    return readGateAtKey(preferences, primaryKey, verified) &&
        memcmp(&verified, &payload, sizeof(payload)) == 0;
}

void loadGate(uint8_t modelIndex) {
    gate = GatePayload{};
    resetRuntime();

    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, GATE_NAMESPACE, false)) {
        return;
    }
    char primaryKey[12];
    char backupKey[12];
    buildKey(modelIndex, false, primaryKey, sizeof(primaryKey));
    buildKey(modelIndex, true, backupKey, sizeof(backupKey));
    if (readGateAtKey(preferences, primaryKey, gate)) {
        StorageHealth_noteRead();
    } else if (readGateAtKey(preferences, backupKey, gate)) {
        StoredGate recovery = {};
        recovery.payload = gate;
        recovery.checksum = checksum(gate);
        const bool restored = preferences.putBytes(
            primaryKey,
            &recovery,
            sizeof(recovery)
        ) == sizeof(recovery);
        if (restored) StorageHealth_noteRecovery();
        else StorageHealth_noteWriteFailure();
        StorageHealth_noteValidationFailure();
        DEBUG_PRINTF(
            "[TELEMETRY] GPS lap gate recovery for model %u: %s\n",
            modelIndex,
            restored ? "restored" : "rewrite failed"
        );
    }
    preferences.end();
}

bool saveGate(const GatePayload &payload) {
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, GATE_NAMESPACE, false)) {
        StorageHealth_noteWriteFailure();
        return false;
    }
    const bool ok = writeGateTransaction(
        preferences,
        activeModelIndex,
        payload
    );
    preferences.end();
    if (ok) StorageHealth_noteWrite();
    else StorageHealth_noteWriteFailure();
    return ok;
}

bool saveGateForModel(uint8_t modelIndex, const GatePayload &payload) {
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, GATE_NAMESPACE, false)) return false;
    const bool ok = writeGateTransaction(preferences, modelIndex, payload);
    preferences.end();
    return ok;
}

bool clearGateForModel(uint8_t modelIndex) {
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, GATE_NAMESPACE, false)) return false;
    char primaryKey[12];
    char backupKey[12];
    buildKey(modelIndex, false, primaryKey, sizeof(primaryKey));
    buildKey(modelIndex, true, backupKey, sizeof(backupKey));
    bool ok = true;
    if (preferences.isKey(primaryKey)) ok = preferences.remove(primaryKey) && ok;
    if (preferences.isKey(backupKey)) ok = preferences.remove(backupKey) && ok;
    preferences.end();
    return ok;
}

bool loadGateForModel(uint8_t modelIndex, GatePayload &out) {
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, GATE_NAMESPACE, true)) return false;
    char primaryKey[12];
    char backupKey[12];
    buildKey(modelIndex, false, primaryKey, sizeof(primaryKey));
    buildKey(modelIndex, true, backupKey, sizeof(backupKey));
    const bool ok = readGateAtKey(preferences, primaryKey, out) ||
        readGateAtKey(preferences, backupKey, out);
    preferences.end();
    return ok;
}

bool validDeleteMarker(const GateDeleteMarker &marker) {
    return marker.magic == DELETE_MAGIC &&
        marker.version == DELETE_VERSION &&
        marker.transactionId != 0 &&
        marker.deletedIndex >= 1 &&
        marker.previousCount >= 2 &&
        marker.deletedIndex <= marker.previousCount &&
        marker.nextDestination >= marker.deletedIndex &&
        marker.nextDestination <= marker.previousCount;
}

bool readDeleteMarkerAt(
    Preferences &preferences,
    const char *key,
    GateDeleteMarker &marker
) {
    return preferences.isKey(key) &&
        preferences.getBytesLength(key) == sizeof(marker) &&
        preferences.getBytes(key, &marker, sizeof(marker)) == sizeof(marker) &&
        validDeleteMarker(marker);
}

bool readDeleteMarker(
    uint32_t &completedTransaction,
    GateDeleteMarker &marker,
    bool &markerValid
) {
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, GATE_NAMESPACE, false)) return false;
    completedTransaction = preferences.getUInt(DELETE_DONE_KEY, 0);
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

bool writeDeleteMarker(const GateDeleteMarker &marker) {
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, GATE_NAMESPACE, false)) return false;
    GateDeleteMarker previous = {};
    const bool havePrevious = readDeleteMarkerAt(
        preferences,
        DELETE_MARKER_KEY,
        previous
    );
    const GateDeleteMarker &recovery = havePrevious ? previous : marker;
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
    GateDeleteMarker verify = {};
    ok = ok && preferences.getBytes(
        DELETE_MARKER_KEY,
        &verify,
        sizeof(verify)
    ) == sizeof(verify) &&
        verify.magic == marker.magic &&
        verify.version == marker.version &&
        verify.transactionId == marker.transactionId &&
        verify.deletedIndex == marker.deletedIndex &&
        verify.previousCount == marker.previousCount &&
        verify.nextDestination == marker.nextDestination &&
        verify.tailRemoved == marker.tailRemoved;
    preferences.end();
    return ok;
}

bool finishDeleteTransaction(uint32_t transactionId) {
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, GATE_NAMESPACE, false)) return false;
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

void pollActiveModel(uint32_t nowMs) {
    if (lastModelPollMs != 0 && nowMs - lastModelPollMs < MODEL_POLL_MS) return;
    lastModelPollMs = nowMs;
    ModelConfig model;
    uint8_t modelIndex = activeModelIndex;
    if (!SharedState_getActiveModel(model, modelIndex, 0) ||
        modelIndex == activeModelIndex) {
        return;
    }
    activeModelIndex = modelIndex;
    loadGate(activeModelIndex);
}

void noteCrossing(uint32_t timestampMs) {
    if (!timing) {
        timing = true;
        lapStartedMs = timestampMs;
        return;
    }
    const uint32_t elapsedMs = timestampMs - lapStartedMs;
    if (elapsedMs < MINIMUM_LAP_MS) return;
    lastLapMs = elapsedMs;
    const bool newRecord = bestLapMs != 0 && elapsedMs < bestLapMs;
    if (bestLapMs == 0 || elapsedMs < bestLapMs) bestLapMs = elapsedMs;
    if (newRecord) {
        VoiceAudioController_requestPrompt(EMBEDDED_VOICE_NEW_LAP_RECORD);
    }
    if (lapCount < UINT16_MAX) lapCount++;
    lapStartedMs = timestampMs;
}

}  // namespace

void GpsLapTimer_begin() {
    ModelConfig model;
    SharedState_getActiveModel(model, activeModelIndex, 0);
    loadGate(activeModelIndex);
    DEBUG_PRINTF(
        "[SYSTEM] GPS lap timer ready: model %u, gate %s\n",
        activeModelIndex,
        gate.valid ? "saved" : "not set"
    );
}

void GpsLapTimer_update() {
    const uint32_t nowMs = millis();
    pollActiveModel(nowMs);

    TelemetryState telemetry;
    if (!SharedState_getTelemetry(telemetry, 0)) return;
    satellites = telemetry.satellites;
    speedDeciKph = telemetry.groundSpeedDeciKph;
    gpsReady = telemetry.online && telemetry.gpsSeen &&
        telemetry.satellites >= MINIMUM_SATELLITES;
    if (!gate.valid || !gpsReady || telemetry.gpsUpdateMs == 0) {
        if (gate.valid && !gpsReady) {
            timing = false;
            lapStartedMs = 0;
        }
        previousPositionValid = false;
        approachSideSeen = false;
        return;
    }
    if (telemetry.gpsUpdateMs == lastGpsTimestampMs) return;

    if (lastGpsTimestampMs != 0 &&
        telemetry.gpsUpdateMs - lastGpsTimestampMs > MAX_GPS_GAP_MS) {
        timing = false;
        lapStartedMs = 0;
        previousPositionValid = false;
        approachSideSeen = false;
    }
    lastGpsTimestampMs = telemetry.gpsUpdateMs;

    const GpsLapGateProjection projection = GpsLapGate_project(
        gate.latitudeDegE7,
        gate.longitudeDegE7,
        gate.approachHeadingCentiDeg,
        telemetry.latitudeDegE7,
        telemetry.longitudeDegE7
    );
    if (projection.distanceM > MAX_REASONABLE_GATE_DISTANCE_M) {
        previousPositionValid = false;
        return;
    }
    if (projection.alongM <= -APPROACH_ARM_DISTANCE_M) {
        approachSideSeen = true;
    }

    const bool crossedForward = previousPositionValid && approachSideSeen &&
        GpsLapGate_crossedForward(
            previousAlongM,
            projection,
            approachSideSeen,
            telemetry.groundSpeedDeciKph,
            GATE_HALF_WIDTH_M,
            MINIMUM_GATE_SPEED_DECI_KPH
        );
    if (crossedForward) {
        noteCrossing(telemetry.gpsUpdateMs);
        approachSideSeen = false;
    }
    previousAlongM = projection.alongM;
    previousPositionValid = true;
}

GpsLapTimerSnapshot GpsLapTimer_snapshot() {
    GpsLapTimerSnapshot snapshot;
    snapshot.gateSet = gate.valid;
    snapshot.gpsReady = gpsReady;
    snapshot.timing = timing;
    snapshot.waitingForApproach = gate.valid && !timing;
    snapshot.satellites = satellites;
    snapshot.speedDeciKph = speedDeciKph;
    snapshot.lapCount = lapCount;
    snapshot.lastLapMs = lastLapMs;
    snapshot.bestLapMs = bestLapMs;
    if (timing && lapStartedMs != 0 && lastGpsTimestampMs >= lapStartedMs) {
        snapshot.currentLapMs = lastGpsTimestampMs - lapStartedMs;
    }
    return snapshot;
}

bool GpsLapTimer_canSetGate(const TelemetryState &telemetry) {
    return telemetry.online && telemetry.gpsSeen &&
        telemetry.gpsUpdateMs != 0 &&
        telemetry.satellites >= MINIMUM_SATELLITES &&
        telemetry.groundSpeedDeciKph >= MINIMUM_GATE_SPEED_DECI_KPH &&
        telemetry.headingCentiDeg < 36000U &&
        (telemetry.latitudeDegE7 != 0 || telemetry.longitudeDegE7 != 0);
}

bool GpsLapTimer_setGate(const TelemetryState &telemetry) {
    if (!GpsLapTimer_canSetGate(telemetry)) return false;
    const GatePayload previous = gate;
    GatePayload replacement;
    replacement.valid = true;
    replacement.latitudeDegE7 = telemetry.latitudeDegE7;
    replacement.longitudeDegE7 = telemetry.longitudeDegE7;
    replacement.approachHeadingCentiDeg = telemetry.headingCentiDeg;
    if (!saveGate(replacement)) {
        gate = previous;
        return false;
    }
    gate = replacement;
    resetRuntime();
    satellites = telemetry.satellites;
    speedDeciKph = telemetry.groundSpeedDeciKph;
    gpsReady = true;
    lastGpsTimestampMs = telemetry.gpsUpdateMs;
    return true;
}

void GpsLapTimer_resetLaps() {
    previousPositionValid = false;
    approachSideSeen = false;
    timing = false;
    lapStartedMs = 0;
    lastLapMs = 0;
    bestLapMs = 0;
    lapCount = 0;
}

bool GpsLapTimer_clearGate() {
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, GATE_NAMESPACE, false)) {
        StorageHealth_noteWriteFailure();
        return false;
    }
    char primaryKey[12];
    char backupKey[12];
    buildKey(activeModelIndex, false, primaryKey, sizeof(primaryKey));
    buildKey(activeModelIndex, true, backupKey, sizeof(backupKey));
    bool ok = true;
    if (preferences.isKey(primaryKey)) ok = preferences.remove(primaryKey) && ok;
    if (preferences.isKey(backupKey)) ok = preferences.remove(backupKey) && ok;
    ok = ok && !preferences.isKey(primaryKey) && !preferences.isKey(backupKey);
    preferences.end();
    if (ok) {
        gate = GatePayload{};
        resetRuntime();
        StorageHealth_noteWrite();
    } else {
        StorageHealth_noteWriteFailure();
    }
    return ok;
}

bool GpsLapTimer_clearAllStoredGates() {
    Preferences preferences;
    if (!SourceTxStorage_openModelPreferences(
            preferences, GATE_NAMESPACE, false)) {
        StorageHealth_noteWriteFailure();
        return false;
    }
    const bool ok = preferences.clear();
    preferences.end();
    if (ok) {
        gate = GatePayload{};
        resetRuntime();
        StorageHealth_noteWrite();
    } else {
        StorageHealth_noteWriteFailure();
    }
    return ok;
}

void GpsLapTimer_onModelCreated(uint8_t modelIndex) {
    if (!clearGateForModel(modelIndex)) {
        DEBUG_PRINTF(
            "[TELEMETRY] Could not clear stale lap gate for model %u\n",
            modelIndex
        );
    }
}

void GpsLapTimer_onModelCopied(
    uint8_t sourceIndex,
    uint8_t destinationIndex
) {
    GatePayload source;
    const bool ok = loadGateForModel(sourceIndex, source)
        ? saveGateForModel(destinationIndex, source)
        : clearGateForModel(destinationIndex);
    if (!ok) {
        DEBUG_PRINTF(
            "[TELEMETRY] Lap gate copy %u -> %u failed\n",
            sourceIndex,
            destinationIndex
        );
    }
    if (destinationIndex == activeModelIndex) loadGate(destinationIndex);
}

void GpsLapTimer_onModelDeleted(
    uint8_t deletedIndex,
    uint8_t previousCount
) {
    uint32_t transactionId = millis();
    if (transactionId == 0) transactionId = 1;
    GpsLapTimer_applyModelDeletion(
        deletedIndex,
        previousCount,
        transactionId
    );
}

bool GpsLapTimer_applyModelDeletion(
    uint8_t deletedIndex,
    uint8_t previousCount,
    uint32_t transactionId
) {
    if (transactionId == 0 || previousCount < 2 ||
        deletedIndex < 1 || deletedIndex > previousCount) return false;

    uint32_t completed = 0;
    GateDeleteMarker marker = {};
    bool markerValid = false;
    if (!readDeleteMarker(completed, marker, markerValid)) return false;
    if (completed == transactionId) {
        return finishDeleteTransaction(transactionId);
    }
    if (markerValid) {
        if (marker.transactionId != transactionId ||
            marker.deletedIndex != deletedIndex ||
            marker.previousCount != previousCount) return false;
    } else {
        marker.transactionId = transactionId;
        marker.deletedIndex = deletedIndex;
        marker.previousCount = previousCount;
        marker.nextDestination = deletedIndex;
        if (!writeDeleteMarker(marker)) return false;
    }

    while (marker.nextDestination < previousCount) {
        const uint8_t destination = marker.nextDestination;
        GatePayload shifted;
        const uint8_t source = destination + 1;
        const bool ok = loadGateForModel(source, shifted)
            ? saveGateForModel(destination, shifted)
            : clearGateForModel(destination);
        if (!ok) {
            DEBUG_PRINTF(
                "[TELEMETRY] Lap gate compact %u -> %u failed\n",
                source,
                destination
            );
            return false;
        }
        marker.nextDestination++;
        if (!writeDeleteMarker(marker)) return false;
    }
    if (!marker.tailRemoved) {
        if (!clearGateForModel(previousCount)) return false;
        marker.tailRemoved = true;
        if (!writeDeleteMarker(marker)) return false;
    }
    if (!finishDeleteTransaction(transactionId)) return false;

    // Deleting can keep the same numeric active index while replacing the
    // model occupying it, so force the next service pass to reload ownership.
    activeModelIndex = 0;
    lastModelPollMs = 0;
    gate = GatePayload{};
    resetRuntime();
    return true;
}

bool GpsLapTimer_onModelReset(uint8_t modelIndex) {
    const bool cleared = clearGateForModel(modelIndex);
    if (!cleared) {
        DEBUG_PRINTF(
            "[TELEMETRY] Could not clear lap gate for reset model %u\n",
            modelIndex
        );
    }
    if (modelIndex == activeModelIndex) {
        gate = GatePayload{};
        resetRuntime();
    }
    return cleared;
}
