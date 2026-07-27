#include "SourceTxUpdater.h"

#include "Config.h"

#if SOURCETX_WIFI_UPDATE

#include <WiFi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <string.h>

#include "Debug.h"
#include "SharedState.h"
#include "SourceTxUpdateKey.h"
#include "SourceTxUpdateTransport.h"

namespace {

constexpr uint8_t MAX_NETWORKS = 8;
constexpr uint32_t CONNECT_TIMEOUT_MS = 18000;

enum WorkerCommand : uint8_t {
    WORKER_CHECK = 1,
    WORKER_INSTALL
};

SourceTxUpdateSnapshot updater;
SourceTxWifiNetwork networks[MAX_NETWORKS];
SourceTxUpdateManifest manifest;
QueueHandle_t workerQueue = nullptr;
TaskHandle_t workerHandle = nullptr;
portMUX_TYPE snapshotMux = portMUX_INITIALIZER_UNLOCKED;
uint32_t connectDeadlineMs = 0;
volatile uint32_t rebootAtMs = 0;

void copyText(char *target, size_t targetSize, const char *source) {
    if (target == nullptr || targetSize == 0) return;
    snprintf(target, targetSize, "%s", source != nullptr ? source : "");
}

void setState(SourceTxUpdateState state, const char *message) {
    portENTER_CRITICAL(&snapshotMux);
    updater.state = state;
    copyText(updater.message, sizeof(updater.message), message);
    portEXIT_CRITICAL(&snapshotMux);
}

void setProgress(uint8_t percent) {
    portENTER_CRITICAL(&snapshotMux);
    updater.progressPercent = percent > 100 ? 100 : percent;
    portEXIT_CRITICAL(&snapshotMux);
}

void setStatus(const char *message) {
    portENTER_CRITICAL(&snapshotMux);
    if (message != nullptr &&
        strcmp(message, "Verifying firmware signature") == 0) {
        updater.state = SOURCE_UPDATE_VERIFYING;
    }
    copyText(updater.message, sizeof(updater.message), message);
    portEXIT_CRITICAL(&snapshotMux);
}

bool isNetworkBusy(SourceTxUpdateState state) {
    return state == SOURCE_UPDATE_CHECKING ||
        state == SOURCE_UPDATE_DOWNLOADING ||
        state == SOURCE_UPDATE_VERIFYING;
}

void fail(const char *message) {
    setState(SOURCE_UPDATE_FAILED, message);
    DEBUG_PRINTF("[UPDATE] %s\n", message != nullptr ? message : "Failed");
}

void publishManifestVersion() {
    portENTER_CRITICAL(&snapshotMux);
    copyText(
        updater.availableVersion,
        sizeof(updater.availableVersion),
        manifest.version
    );
    portEXIT_CRITICAL(&snapshotMux);
}

void workerTask(void *) {
    WorkerCommand command;
    char error[72];
    for (;;) {
        if (xQueueReceive(workerQueue, &command, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        error[0] = '\0';
        if (command == WORKER_CHECK) {
            manifest = SourceTxUpdateManifest();
            if (!SourceTxUpdateTransport_check(
                    manifest,
                    setStatus,
                    error,
                    sizeof(error)
                )) {
                fail(error[0] != '\0' ? error : "Update check failed");
                continue;
            }
            publishManifestVersion();
            if (manifest.firmwareSize == 0) {
                setState(SOURCE_UPDATE_CURRENT, "Latest version installed");
            } else {
                setState(SOURCE_UPDATE_AVAILABLE, "Update ready to install");
            }
        } else if (command == WORKER_INSTALL) {
            setProgress(0);
            if (!SourceTxUpdateTransport_install(
                    manifest,
                    setStatus,
                    setProgress,
                    error,
                    sizeof(error)
                )) {
                fail(error[0] != '\0' ? error : "Installation failed");
                continue;
            }
            setProgress(100);
            setState(SOURCE_UPDATE_SUCCESS, "Installed; restarting SourceTX");
            rebootAtMs = millis() + 1800U;
        }
    }
}

void clearNetworks() {
    memset(networks, 0, sizeof(networks));
    portENTER_CRITICAL(&snapshotMux);
    updater.networkCount = 0;
    portEXIT_CRITICAL(&snapshotMux);
}

void sortNetworks(uint8_t count) {
    for (uint8_t i = 0; i < count; i++) {
        for (uint8_t j = i + 1; j < count; j++) {
            if (networks[j].rssi <= networks[i].rssi) continue;
            const SourceTxWifiNetwork swap = networks[i];
            networks[i] = networks[j];
            networks[j] = swap;
        }
    }
}

void collectScanResults(int16_t resultCount) {
    clearNetworks();
    uint8_t stored = 0;
    for (int16_t source = 0; source < resultCount; source++) {
        const String foundSsid = WiFi.SSID(source);
        if (foundSsid.length() == 0) continue;
        int existing = -1;
        for (uint8_t i = 0; i < stored; i++) {
            if (foundSsid.equals(networks[i].ssid)) {
                existing = i;
                break;
            }
        }
        const int32_t rssi = WiFi.RSSI(source);
        if (existing >= 0) {
            if (rssi > networks[existing].rssi) {
                networks[existing].rssi = rssi;
            }
            continue;
        }
        if (stored >= MAX_NETWORKS) continue;
        copyText(networks[stored].ssid, sizeof(networks[stored].ssid),
            foundSsid.c_str());
        networks[stored].rssi = rssi;
        networks[stored].secured =
            WiFi.encryptionType(source) != WIFI_AUTH_OPEN;
        stored++;
    }
    sortNetworks(stored);
    WiFi.scanDelete();
    portENTER_CRITICAL(&snapshotMux);
    updater.networkCount = stored;
    portEXIT_CRITICAL(&snapshotMux);
    setState(
        SOURCE_UPDATE_NETWORKS_READY,
        stored > 0 ? "Select a Wi-Fi network" : "No Wi-Fi networks found"
    );
}

}  // namespace

void SourceTxUpdater_begin() {
    updater = SourceTxUpdateSnapshot();
    updater.keyProvisioned = SourceTxUpdater_keyProvisioned();
    setState(
        SOURCE_UPDATE_OFF,
        updater.keyProvisioned ? "Ready for signed updates"
                               : "Signing key required"
    );
    workerQueue = xQueueCreate(2, sizeof(WorkerCommand));
    if (workerQueue == nullptr || xTaskCreatePinnedToCore(
            workerTask,
            "SourceTxUpdate",
            12288,
            nullptr,
            1,
            &workerHandle,
            0
        ) != pdPASS) {
        workerHandle = nullptr;
        fail("Update worker unavailable");
    }
}

bool SourceTxUpdater_keyProvisioned() {
    return SOURCETX_UPDATE_PUBLIC_KEY_PEM[0] != '\0';
}

bool SourceTxUpdater_start() {
    if (updater.active || workerHandle == nullptr ||
        !SourceTxUpdater_keyProvisioned()) {
        return false;
    }
    SharedState_setSystemMode(SYSTEM_MODE_MAINTENANCE);
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.disconnect(true, false);
    clearNetworks();
    manifest = SourceTxUpdateManifest();
    portENTER_CRITICAL(&snapshotMux);
    updater.active = true;
    updater.progressPercent = 0;
    updater.ssid[0] = '\0';
    updater.availableVersion[0] = '\0';
    portEXIT_CRITICAL(&snapshotMux);
    DEBUG_PRINTLN("[UPDATE] Safe maintenance mode entered; CRSF TX inhibited");
    return SourceTxUpdater_scan();
}

void SourceTxUpdater_stop() {
    const SourceTxUpdateSnapshot current = SourceTxUpdater_snapshot();
    if (!current.active || isNetworkBusy(current.state) ||
        current.state == SOURCE_UPDATE_SUCCESS) {
        return;
    }
    WiFi.scanDelete();
    WiFi.disconnect(true, false);
    WiFi.mode(WIFI_OFF);
    clearNetworks();
    portENTER_CRITICAL(&snapshotMux);
    updater.active = false;
    updater.progressPercent = 0;
    updater.ssid[0] = '\0';
    updater.availableVersion[0] = '\0';
    portEXIT_CRITICAL(&snapshotMux);
    setState(SOURCE_UPDATE_OFF, "Ready for signed updates");
    SharedState_setSystemMode(SYSTEM_MODE_TX);
    DEBUG_PRINTLN("[UPDATE] Maintenance mode exited; CRSF TX restored");
}

bool SourceTxUpdater_scan() {
    const SourceTxUpdateSnapshot current = SourceTxUpdater_snapshot();
    if (!current.active || isNetworkBusy(current.state)) return false;
    WiFi.disconnect(false, false);
    WiFi.scanDelete();
    clearNetworks();
    if (WiFi.scanNetworks(true, false, false, 120) == WIFI_SCAN_FAILED) {
        fail("Wi-Fi scan could not start");
        return false;
    }
    setState(SOURCE_UPDATE_SCANNING, "Scanning for Wi-Fi networks");
    return true;
}

bool SourceTxUpdater_connect(uint8_t networkIndex, const char *password) {
    const SourceTxUpdateSnapshot current = SourceTxUpdater_snapshot();
    if (!current.active || networkIndex >= current.networkCount ||
        isNetworkBusy(current.state)) {
        return false;
    }
    const SourceTxWifiNetwork &network = networks[networkIndex];
    portENTER_CRITICAL(&snapshotMux);
    copyText(updater.ssid, sizeof(updater.ssid), network.ssid);
    portEXIT_CRITICAL(&snapshotMux);
    WiFi.disconnect(false, false);
    WiFi.begin(network.ssid, password != nullptr ? password : "");
    connectDeadlineMs = millis() + CONNECT_TIMEOUT_MS;
    setState(SOURCE_UPDATE_CONNECTING, "Connecting to Wi-Fi");
    return true;
}

bool SourceTxUpdater_check() {
    const SourceTxUpdateSnapshot current = SourceTxUpdater_snapshot();
    if (!current.active || WiFi.status() != WL_CONNECTED ||
        isNetworkBusy(current.state)) {
        return false;
    }
    const WorkerCommand command = WORKER_CHECK;
    setState(SOURCE_UPDATE_CHECKING, "Checking for SourceTX updates");
    if (xQueueSend(workerQueue, &command, 0) != pdTRUE) {
        fail("Update worker is busy");
        return false;
    }
    return true;
}

bool SourceTxUpdater_install() {
    const SourceTxUpdateSnapshot current = SourceTxUpdater_snapshot();
    if (!current.active || current.state != SOURCE_UPDATE_AVAILABLE ||
        WiFi.status() != WL_CONNECTED) {
        return false;
    }
    const WorkerCommand command = WORKER_INSTALL;
    setState(SOURCE_UPDATE_DOWNLOADING, "Preparing signed download");
    if (xQueueSend(workerQueue, &command, 0) != pdTRUE) {
        fail("Update worker is busy");
        return false;
    }
    return true;
}

void SourceTxUpdater_update() {
    const SourceTxUpdateSnapshot current = SourceTxUpdater_snapshot();
    if (current.state == SOURCE_UPDATE_SCANNING) {
        const int16_t result = WiFi.scanComplete();
        if (result >= 0) collectScanResults(result);
        else if (result == WIFI_SCAN_FAILED) fail("Wi-Fi scan failed");
    } else if (current.state == SOURCE_UPDATE_CONNECTING) {
        if (WiFi.status() == WL_CONNECTED) {
            setState(SOURCE_UPDATE_CONNECTED, "Wi-Fi connected");
        } else if ((int32_t)(millis() - connectDeadlineMs) >= 0) {
            WiFi.disconnect(false, false);
            fail("Wi-Fi connection timed out");
        }
    }
    if (rebootAtMs != 0 && (int32_t)(millis() - rebootAtMs) >= 0) {
        ESP.restart();
    }
}

SourceTxUpdateSnapshot SourceTxUpdater_snapshot() {
    SourceTxUpdateSnapshot copy;
    portENTER_CRITICAL(&snapshotMux);
    copy = updater;
    portEXIT_CRITICAL(&snapshotMux);
    copy.keyProvisioned = SourceTxUpdater_keyProvisioned();
    copy.connected = copy.active && WiFi.status() == WL_CONNECTED;
    return copy;
}

bool SourceTxUpdater_network(uint8_t index, SourceTxWifiNetwork &network) {
    const SourceTxUpdateSnapshot current = SourceTxUpdater_snapshot();
    if (index >= current.networkCount || index >= MAX_NETWORKS) return false;
    network = networks[index];
    return true;
}

#endif
