#include "SourceTxUpdater.h"

#include "Config.h"

#if SOURCETX_WIFI_UPDATE

#include <WiFi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <string.h>
#if SOURCETX_RECOVERY_UPDATER
#include <esp_ota_ops.h>
#include <esp_partition.h>
#endif

#include "Debug.h"
#if !SOURCETX_RECOVERY_UPDATER
#include "DashboardClock.h"
#include "SharedState.h"
#include "StartupPreflight.h"
#endif
#include "SourceTxUpdateKey.h"
#include "FirmwareUpdateJournal.h"
#include "FirmwareInfo.h"
#include "RecoveryUpdateSession.h"
#include "SourceTxUpdateTransport.h"
#include "SourceTxWifiCredentials.h"

namespace {

constexpr uint8_t MAX_NETWORKS = 12;
constexpr uint32_t CONNECT_TIMEOUT_MS = 18000;
constexpr uint32_t SCAN_RADIO_SETTLE_MS = 350;
constexpr uint32_t SCAN_RETRY_SETTLE_MS = 250;
constexpr uint32_t SCAN_DWELL_MS = 220;
constexpr uint8_t MAX_SCAN_ATTEMPTS = 2;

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
char pendingPassword[64] = {0};
bool rememberPendingPassword = false;
bool scanRunning = false;
uint8_t scanAttempt = 0;
uint32_t scanStartAtMs = 0;
volatile uint8_t lastDisconnectReason = 0;
volatile bool connectAttemptActive = false;
bool dashboardClockSynced = false;

#if SOURCETX_RECOVERY_UPDATER
bool bootMainApplication() {
    const esp_partition_t *application = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP,
        ESP_PARTITION_SUBTYPE_APP_OTA_0,
        nullptr
    );
    return application != nullptr &&
        esp_ota_set_boot_partition(application) == ESP_OK;
}
#endif

bool authenticationFailure(uint8_t reason) {
    return reason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT ||
        reason == WIFI_REASON_AUTH_FAIL ||
        reason == WIFI_REASON_HANDSHAKE_TIMEOUT ||
        reason == WIFI_REASON_802_1X_AUTH_FAILED ||
        reason == WIFI_REASON_MIC_FAILURE;
}

void handleWifiEvent(WiFiEvent_t event, WiFiEventInfo_t info) {
    if (event != ARDUINO_EVENT_WIFI_STA_DISCONNECTED ||
        !connectAttemptActive) {
        return;
    }
    lastDisconnectReason = info.wifi_sta_disconnected.reason;
}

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
                    updater.installedVersion,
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
            char fromVersion[16] = {0};
            if (!RecoveryUpdateSession_loadCurrentVersion(
                    fromVersion,
                    sizeof(fromVersion)
                )) {
                copyText(fromVersion, sizeof(fromVersion),
                    SOURCETX_FIRMWARE_VERSION);
            }
            // Journal before changing the boot partition. If NVS cannot make
            // the update recoverable/reportable, do not install the image.
            if (!FirmwareUpdateJournal_record(
                    fromVersion,
                    manifest.version
                )) {
                fail("Update journal could not be saved");
                continue;
            }
            if (!SourceTxUpdateTransport_install(
                    manifest,
                    setStatus,
                    setProgress,
                    error,
                    sizeof(error)
                )) {
                if (!FirmwareUpdateJournal_clear()) {
                    DEBUG_PRINTLN("[UPDATE] Failed install left a stale journal");
                }
                fail(error[0] != '\0' ? error : "Installation failed");
                continue;
            }
            setProgress(100);
            RecoveryUpdateSession_clear();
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

void clearPendingPassword() {
    memset(pendingPassword, 0, sizeof(pendingPassword));
    rememberPendingPassword = false;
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

bool startAsyncScan() {
    WiFi.scanDelete();
    scanAttempt++;
    const int16_t result = WiFi.scanNetworks(
        true,
        false,
        false,
        SCAN_DWELL_MS
    );
    if (result == WIFI_SCAN_FAILED) return false;
    scanRunning = true;
    return true;
}

void scheduleScanRetry(const char *message) {
    WiFi.scanDelete();
    scanRunning = false;
    scanStartAtMs = millis() + SCAN_RETRY_SETTLE_MS;
    setStatus(message);
}

}  // namespace

void SourceTxUpdater_begin() {
    updater = SourceTxUpdateSnapshot();
#if SOURCETX_RECOVERY_UPDATER
    if (!RecoveryUpdateSession_loadCurrentVersion(
            updater.installedVersion,
            sizeof(updater.installedVersion))) {
        copyText(updater.installedVersion,
            sizeof(updater.installedVersion), SOURCETX_FIRMWARE_VERSION);
    }
#else
    copyText(updater.installedVersion,
        sizeof(updater.installedVersion), SOURCETX_FIRMWARE_VERSION);
#endif
    clearPendingPassword();
    updater.keyProvisioned = SourceTxUpdater_keyProvisioned();
    WiFi.onEvent(handleWifiEvent);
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
#if !SOURCETX_RECOVERY_UPDATER
    SharedState_setSystemMode(SYSTEM_MODE_MAINTENANCE);
#endif
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    // Keep STA running before the first scan.
    WiFi.disconnect(false, false);
    SourceTxUpdateTransport_resetSecureClockSync();
    dashboardClockSynced = false;
    clearNetworks();
    manifest = SourceTxUpdateManifest();
    clearPendingPassword();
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
    SourceTxUpdateTransport_resetSecureClockSync();
    WiFi.disconnect(true, false);
    WiFi.mode(WIFI_OFF);
    scanRunning = false;
    connectAttemptActive = false;
    scanAttempt = 0;
    clearPendingPassword();
    clearNetworks();
    portENTER_CRITICAL(&snapshotMux);
    updater.active = false;
    updater.progressPercent = 0;
    updater.ssid[0] = '\0';
    updater.availableVersion[0] = '\0';
    portEXIT_CRITICAL(&snapshotMux);
    setState(SOURCE_UPDATE_OFF, "Ready for signed updates");
#if SOURCETX_RECOVERY_UPDATER
    if (!bootMainApplication()) {
        fail("SourceTX application is unavailable");
        return;
    }
    FirmwareUpdateJournal_clear();
    RecoveryUpdateSession_clear();
    rebootAtMs = millis() + 700U;
    DEBUG_PRINTLN("[UPDATE] Returning to SourceTX");
#else
    // Re-arm preflight before Core 0 observes TX mode.
    StartupPreflight_requireRecheck();
    SharedState_setSystemMode(SYSTEM_MODE_TX);
    DEBUG_PRINTLN(
        "[UPDATE] Maintenance exited; fresh preflight required"
    );
#endif
}

bool SourceTxUpdater_scan() {
    const SourceTxUpdateSnapshot current = SourceTxUpdater_snapshot();
    if (!current.active || isNetworkBusy(current.state)) return false;
    WiFi.disconnect(false, false);
    WiFi.scanDelete();
    clearNetworks();
    scanRunning = false;
    scanAttempt = 0;
    scanStartAtMs = millis() + SCAN_RADIO_SETTLE_MS;
    setState(SOURCE_UPDATE_SCANNING, "Scanning for Wi-Fi networks");
    return true;
}

bool SourceTxUpdater_connect(
    uint8_t networkIndex,
    const char *password,
    bool rememberPassword
) {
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
    SourceTxUpdateTransport_resetSecureClockSync();
    const char *safePassword = password != nullptr ? password : "";
    clearPendingPassword();
    if (rememberPassword) {
        copyText(pendingPassword, sizeof(pendingPassword), safePassword);
        rememberPendingPassword = true;
    }
    lastDisconnectReason = 0;
    WiFi.begin(network.ssid, safePassword);
    connectAttemptActive = true;
    connectDeadlineMs = millis() + CONNECT_TIMEOUT_MS;
    setState(SOURCE_UPDATE_CONNECTING, "Connecting to Wi-Fi");
    return true;
}

bool SourceTxUpdater_savedPassword(
    uint8_t networkIndex,
    char *password,
    size_t passwordSize
) {
    const SourceTxUpdateSnapshot current = SourceTxUpdater_snapshot();
    if (networkIndex >= current.networkCount || networkIndex >= MAX_NETWORKS) {
        return false;
    }
    return SourceTxWifiCredentials_load(
        networks[networkIndex].ssid,
        password,
        passwordSize
    );
}

bool SourceTxUpdater_check() {
    const SourceTxUpdateSnapshot current = SourceTxUpdater_snapshot();
    if (!current.active || WiFi.status() != WL_CONNECTED ||
        isNetworkBusy(current.state)) {
        return false;
    }
    const WorkerCommand command = WORKER_CHECK;
    // A failed SNTP session is recoverable in-place; CHECK always gets a
    // fresh attempt instead of requiring the operator to leave update mode.
    SourceTxUpdateTransport_resetSecureClockSync();
    setState(SOURCE_UPDATE_CHECKING, "Checking for SourceTX updates");
    if (xQueueSend(workerQueue, &command, 0) != pdTRUE) {
        fail("Update worker is busy");
        return false;
    }
    return true;
}

bool SourceTxUpdater_install() {
#if SOURCETX_BURN_IN_TEST
    fail("Burn-in build blocks firmware installation");
    return false;
#endif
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
        if (!scanRunning) {
            if ((int32_t)(millis() - scanStartAtMs) >= 0 &&
                !startAsyncScan()) {
                if (scanAttempt < MAX_SCAN_ATTEMPTS) {
                    scheduleScanRetry("Retrying Wi-Fi scan");
                } else {
                    fail("Wi-Fi scan failed");
                }
            }
        } else {
            const int16_t result = WiFi.scanComplete();
            if (result > 0) {
                scanRunning = false;
                collectScanResults(result);
            } else if (result == 0) {
                if (scanAttempt < MAX_SCAN_ATTEMPTS) {
                    scheduleScanRetry("No networks yet; scanning again");
                } else {
                    scanRunning = false;
                    collectScanResults(0);
                }
            } else if (result == WIFI_SCAN_FAILED) {
                if (scanAttempt < MAX_SCAN_ATTEMPTS) {
                    scheduleScanRetry("Retrying Wi-Fi scan");
                } else {
                    scanRunning = false;
                    fail("Wi-Fi scan failed");
                }
            }
        }
    } else if (current.state == SOURCE_UPDATE_CONNECTING) {
        if (WiFi.status() == WL_CONNECTED) {
            connectAttemptActive = false;
            if (rememberPendingPassword) {
                SourceTxWifiCredentials_save(
                    current.ssid,
                    pendingPassword
                );
            }
            clearPendingPassword();
            SourceTxUpdateTransport_prepareSecureClock();
            setState(SOURCE_UPDATE_CONNECTED, "Wi-Fi connected");
        } else if (authenticationFailure(lastDisconnectReason)) {
            connectAttemptActive = false;
            WiFi.disconnect(false, false);
            clearPendingPassword();
            fail("Authentication failed; check Wi-Fi password");
        } else if (lastDisconnectReason == WIFI_REASON_NO_AP_FOUND) {
            connectAttemptActive = false;
            WiFi.disconnect(false, false);
            clearPendingPassword();
            fail("Wi-Fi network not found; rescan and retry");
        } else if ((int32_t)(millis() - connectDeadlineMs) >= 0) {
            connectAttemptActive = false;
            WiFi.disconnect(false, false);
            clearPendingPassword();
            fail("Wi-Fi connection timed out");
        }
    }
#if !SOURCETX_RECOVERY_UPDATER
    const SourceTxUpdateSnapshot refreshed = SourceTxUpdater_snapshot();
    if (!dashboardClockSynced && refreshed.active &&
        WiFi.status() == WL_CONNECTED &&
        DashboardClock_syncFromSystemTime()) {
        dashboardClockSynced = true;
        DEBUG_PRINTLN("[UPDATE] Dashboard clock reconciled from NTP");
    }
#endif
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
