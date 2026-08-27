#include "ReceiverIdentityManager.h"

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <string.h>

#include "CrsfDeviceManager.h"
#include "CrsfProtocol.h"
#include "Debug.h"

namespace {

constexpr uint32_t PROBE_RETRY_MS = 650;
constexpr uint32_t IDENTITY_FRESH_MS = 2200;
constexpr uint8_t MAX_PROBE_ATTEMPTS = 4;
// ExpressLRS currently fills the CRSF serial field with the literal ASCII
// string "ELRS". It is a protocol family marker, not a physical receiver ID.
constexpr uint32_t GENERIC_ELRS_SERIAL = 0x454C5253UL;

SemaphoreHandle_t identityMutex = nullptr;
ReceiverIdentitySnapshot state;
uint32_t probeStartedMs = 0;
uint32_t lastProbeRequestMs = 0;

bool atOrAfter(uint32_t value, uint32_t reference) {
    return (int32_t)(value - reference) >= 0;
}

void publish(const ReceiverIdentitySnapshot &next) {
    if (identityMutex == nullptr) return;
    if (xSemaphoreTake(identityMutex, 0) != pdTRUE) return;
    state = next;
    xSemaphoreGive(identityMutex);
}

}  // namespace

bool ReceiverIdentityManager_begin() {
    if (identityMutex != nullptr) return true;
    identityMutex = xSemaphoreCreateMutex();
    if (identityMutex == nullptr) return false;
    state = ReceiverIdentitySnapshot();
    DEBUG_PRINTLN("[SYSTEM] Receiver identity manager ready");
    return true;
}

void ReceiverIdentityManager_startProbe() {
    if (identityMutex == nullptr && !ReceiverIdentityManager_begin()) return;
    const uint32_t now = millis();
    probeStartedMs = now;
    // Permit an immediate request in update(), including across millis wrap.
    lastProbeRequestMs = now - PROBE_RETRY_MS;
    ReceiverIdentitySnapshot next;
    next.linkOnline = true;
    next.probeActive = true;
    publish(next);
    DEBUG_PRINTLN("[RXMATCH] Fresh receiver identity probe started");
}

void ReceiverIdentityManager_cancelProbe() {
    probeStartedMs = 0;
    lastProbeRequestMs = 0;
    publish(ReceiverIdentitySnapshot());
}

void ReceiverIdentityManager_update(bool linkOnline) {
    ReceiverIdentitySnapshot next;
    if (!ReceiverIdentityManager_snapshot(next)) return;

    if (!linkOnline) {
        if (next.linkOnline || next.probeActive || next.valid || next.fresh) {
            probeStartedMs = 0;
            lastProbeRequestMs = 0;
            publish(ReceiverIdentitySnapshot());
        }
        return;
    }

    next.linkOnline = true;
    if (!next.probeActive || probeStartedMs == 0) {
        publish(next);
        return;
    }

    const uint32_t now = millis();
    if (
        next.probeAttempts < MAX_PROBE_ATTEMPTS &&
        now - lastProbeRequestMs >= PROBE_RETRY_MS
    ) {
        // Fall back to broadcast discovery after targeted 0xEC probes.
        const uint8_t destination = next.probeAttempts < 2
            ? CRSF_ADDRESS_CRSF_RECEIVER
            : CRSF_ADDRESS_BROADCAST;
        if (CrsfDeviceManager_requestDeviceProbe(destination)) {
            lastProbeRequestMs = now;
            next.probeAttempts++;
        }
    }

    CrsfDeviceSnapshot first;
    uint8_t distinctValidIdentities = 0;
    bool unsupportedIdentitySeen = false;
    for (uint8_t index = 0; index < CRSF_DEVICE_CACHE_MAX; index++) {
        CrsfDeviceSnapshot device;
        if (!CrsfDeviceManager_getDevice(index, device) ||
            device.address != CRSF_ADDRESS_CRSF_RECEIVER ||
            !atOrAfter(device.lastSeenMs, probeStartedMs) ||
            now - device.lastSeenMs > IDENTITY_FRESH_MS) {
            continue;
        }

        if (
            device.serialNumber == 0 ||
            device.serialNumber == GENERIC_ELRS_SERIAL
        ) {
            // Do not bind all ExpressLRS receivers to one shared "ELRS"
            // CRSF hardware ID identifies a product version, not one receiver.
            unsupportedIdentitySeen = true;
            continue;
        }

        if (distinctValidIdentities == 0) {
            first = device;
            distinctValidIdentities = 1;
            continue;
        }
        if (device.serialNumber != first.serialNumber) {
            distinctValidIdentities++;
        } else if (device.hardwareId != first.hardwareId) {
            // A repeated serial with different hardware is itself a conflict.
            distinctValidIdentities++;
        }
    }

    next.multipleReceivers = distinctValidIdentities > 1;
    next.unsupported = unsupportedIdentitySeen;
    next.valid = distinctValidIdentities == 1 && !next.unsupported;
    next.fresh = next.valid;
    if (next.valid) {
        snprintf(next.deviceName, sizeof(next.deviceName), "%s", first.name);
        next.serialNumber = first.serialNumber;
        next.hardwareId = first.hardwareId;
        next.firmwareId = first.firmwareId;
        next.observedAtMs = first.lastSeenMs;
        next.probeActive = false;
    } else {
        next.deviceName[0] = '\0';
        next.serialNumber = 0;
        next.hardwareId = 0;
        next.firmwareId = 0;
        next.observedAtMs = 0;
    }
    publish(next);
}

bool ReceiverIdentityManager_snapshot(ReceiverIdentitySnapshot &out) {
    if (identityMutex == nullptr) return false;
    if (xSemaphoreTake(identityMutex, 0) != pdTRUE) return false;
    out = state;
    xSemaphoreGive(identityMutex);
    return true;
}
