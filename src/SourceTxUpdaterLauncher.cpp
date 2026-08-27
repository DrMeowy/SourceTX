#include "SourceTxUpdater.h"

#include "Config.h"

#if SOURCETX_RECOVERY_LAUNCHER

#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <stdio.h>

#include "Debug.h"
#include "FirmwareInfo.h"
#include "RecoveryUpdateSession.h"
#include "SharedState.h"
#include "SourceTxUpdateKey.h"
#include "StartupPreflight.h"

namespace {

SourceTxUpdateSnapshot updater;
uint32_t restartAtMs = 0;

void setMessage(const char *message) {
    snprintf(updater.message, sizeof(updater.message), "%s",
        message != nullptr ? message : "");
}

}  // namespace

void SourceTxUpdater_begin() {
    updater = SourceTxUpdateSnapshot();
    snprintf(updater.installedVersion, sizeof(updater.installedVersion),
        "%s", SOURCETX_FIRMWARE_VERSION);
    updater.keyProvisioned = SourceTxUpdater_keyProvisioned();
    setMessage(updater.keyProvisioned
        ? "Ready to enter Update Mode"
        : "Signing key required");
}

bool SourceTxUpdater_keyProvisioned() {
    return SOURCETX_UPDATE_PUBLIC_KEY_PEM[0] != '\0';
}

bool SourceTxUpdater_start() {
    if (updater.active || !SourceTxUpdater_keyProvisioned()) return false;
    if (!RecoveryUpdateSession_saveCurrentVersion(
            SOURCETX_FIRMWARE_VERSION
        )) {
        updater.state = SOURCE_UPDATE_FAILED;
        setMessage("Update session could not be saved");
        return false;
    }
    const esp_partition_t *factory = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP,
        ESP_PARTITION_SUBTYPE_APP_FACTORY,
        nullptr
    );
    if (factory == nullptr || esp_ota_set_boot_partition(factory) != ESP_OK) {
        RecoveryUpdateSession_clear();
        updater.state = SOURCE_UPDATE_FAILED;
        setMessage("Recovery updater missing; run factory installation");
        DEBUG_PRINTLN("[UPDATE] Recovery image validation failed");
        return false;
    }
    SharedState_setSystemMode(SYSTEM_MODE_MAINTENANCE);
    updater.active = true;
    updater.state = SOURCE_UPDATE_CHECKING;
    setMessage("Restarting into Update Mode");
    restartAtMs = millis() + 350U;
    DEBUG_PRINTLN("[UPDATE] Recovery updater selected");
    return true;
}

void SourceTxUpdater_stop() {
    if (!updater.active) return;
    restartAtMs = 0;
    RecoveryUpdateSession_clear();
    updater.active = false;
    updater.state = SOURCE_UPDATE_OFF;
    StartupPreflight_requireRecheck();
    SharedState_setSystemMode(SYSTEM_MODE_TX);
}

bool SourceTxUpdater_scan() { return false; }
bool SourceTxUpdater_connect(uint8_t, const char *, bool) { return false; }
bool SourceTxUpdater_savedPassword(uint8_t, char *, size_t) { return false; }
bool SourceTxUpdater_check() { return false; }
bool SourceTxUpdater_install() { return false; }

void SourceTxUpdater_update() {
    if (restartAtMs != 0 && (int32_t)(millis() - restartAtMs) >= 0) {
        ESP.restart();
    }
}

SourceTxUpdateSnapshot SourceTxUpdater_snapshot() { return updater; }
bool SourceTxUpdater_network(uint8_t, SourceTxWifiNetwork &) { return false; }

#endif
